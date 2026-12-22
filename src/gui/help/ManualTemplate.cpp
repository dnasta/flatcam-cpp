#include "gui/help/ManualTemplate.h"

#include <QRegularExpression>
#include <vector>

namespace flatcam::gui {

QString renderManualTemplate(const QString& html,
                             const std::function<std::optional<HelpValue>(QChar kind, const QString& name)>& resolve) {
    if (!html.contains("{{")) return html;
    static const QRegularExpression re(R"(\{\{\s*(ifnot|if|else|endif|([wp]):)\s*([^}]*?)\s*\}\})");
    struct Level { bool parentShown; bool cond; };
    std::vector<Level> stack;
    auto shown = [&stack] { return stack.empty() || (stack.back().parentShown && stack.back().cond); };
    auto lookup = [&resolve](const QString& spec) -> std::optional<HelpValue> {
        if (spec.size() < 3 || spec[1] != ':') return std::nullopt;
        return resolve(spec[0], spec.mid(2).trimmed());
    };
    QString out;
    out.reserve(html.size());
    qsizetype pos = 0;
    auto it = re.globalMatch(html);
    while (it.hasNext()) {
        const auto m = it.next();
        if (shown()) out += html.mid(pos, m.capturedStart() - pos);
        pos = m.capturedEnd();
        const QString word = m.captured(1);
        if (!m.captured(2).isEmpty()) {  // {{w:x}} / {{p:x}}
            if (shown()) {
                const auto v = resolve(m.captured(2).at(0), m.captured(3));
                out += v ? "<b>" + v->display + "</b>" : QString("-");
            }
        } else if (word == "if" || word == "ifnot") {
            // "w:miembro=valor": el estado de ese control contra el valor
            const QString spec = m.captured(3);
            const qsizetype eq = spec.indexOf('=');
            bool cond = false;
            if (eq > 0) {
                const auto v = lookup(spec.left(eq).trimmed());
                const QString want = spec.mid(eq + 1).trimmed();
                if (v) cond = v->matches.contains(want, Qt::CaseInsensitive);
                if (word == "ifnot" && v) cond = !cond;
                if (word == "ifnot" && !v) cond = false;
            }
            stack.push_back({shown(), cond});
        } else if (word == "else") {
            if (!stack.empty()) stack.back().cond = !stack.back().cond;
        } else if (word == "endif") {
            if (!stack.empty()) stack.pop_back();
        }
    }
    if (shown()) out += html.mid(pos);
    return out;
}

}  // namespace flatcam::gui
