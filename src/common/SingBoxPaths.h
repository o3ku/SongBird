#pragma once

#include <QString>

// Names sing-box uses for the files it keeps on disk.
namespace SingBoxPaths {

// Directory, directly under the application directory, holding the compiled rule-set files that
// `route.rule_set` entries point at. Three places have to agree on the name, which is why it is not
// private to any one of them: the config generator writes the paths into the config
// (`SingBoxRoutingConfigFragments`), the downloader saves the `.srs` files there
// (`GeoResourceUpdateService`), and the startup check asks whether they are already present
// (`ProxySession`). A second copy of the literal is a second place to change when the layout moves,
// and only one of them failing is what makes it a bug instead of a rename.
//
// Not to be confused with the `rule-set` in `GitHubUrls::singRuleSetDownloadUrl`: that one is the
// *branch name* of the upstream sing-geosite/sing-geoip repositories, and it only coincides with this
// directory name. Sharing a constant between them would tie our local layout to someone else's branch
// name, so a rename here would silently point the downloader at a branch that does not exist.
inline QString ruleSetDirectoryName()
{
    return QStringLiteral("rule-set");
}

// Whether a rule-set tag may become a file name and a URL path segment.
//
// The tag is built from a routing value the user (or an imported config)
// typed -- `geosite:<value>` becomes `geosite-<value>` -- and every consumer
// then interpolates it into `<app>/rule-set/<tag>.srs` on disk and into the
// raw-content URL it is downloaded from. Checking only the `geosite-` /
// `geoip-` prefix, as the consumers used to, lets `geosite:../../x` through:
// the download writes outside the rule-set directory and the URL walks out
// of the rule-set branch. So the category part is an allow-list, not a
// block-list: ASCII letters and digits plus the punctuation upstream
// category names actually use (`-`, and `!` in `category-ai-!cn` /
// `geolocation-!cn` / `tld-!cn`, plus `+`, `.`, `_`). Everything else --
// `/`, `\`, `%` (an encoded separator), whitespace, `:` -- is refused, as
// are an empty category, a category that does not start with a letter or
// digit, and any `..`, which no published category contains. Every place
// that turns a tag into a path or a URL goes through this one check, so the
// generator, the downloader and the startup scan cannot disagree about
// which tags exist.
inline bool isValidRuleSetTag(const QString& tag)
{
    QString category;
    if (tag.startsWith(QStringLiteral("geosite-"))) {
        category = tag.mid(8);
    } else if (tag.startsWith(QStringLiteral("geoip-"))) {
        category = tag.mid(6);
    } else {
        return false;
    }

    if (category.isEmpty() || category.contains(QStringLiteral(".."))) {
        return false;
    }

    for (int i = 0; i < category.size(); ++i) {
        const ushort code = category.at(i).unicode();
        const bool letterOrDigit = (code >= 'a' && code <= 'z')
            || (code >= 'A' && code <= 'Z')
            || (code >= '0' && code <= '9');
        if (i == 0) {
            if (!letterOrDigit) {
                return false;
            }
            continue;
        }
        const bool punctuation = code == '-' || code == '!' || code == '+'
            || code == '.' || code == '_';
        if (!letterOrDigit && !punctuation) {
            return false;
        }
    }
    return true;
}

} // namespace SingBoxPaths
