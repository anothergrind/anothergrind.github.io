// Small Markdown to HTML converter covering what the site's pages use.
// shortcut: no tables, footnotes or reference links; swap in the cmark library if posts need them.
#pragma once

#include <cctype>
#include <cstddef>
#include <sstream>
#include <stdexcept>
#include <string>
#include <vector>

using namespace std;

struct ListMarker {
    bool found = false;
    bool ordered = false;
    size_t indent = 0;
    size_t content_start = 0;
};

inline bool is_space(char c) {
    return c == ' ' || c == '\t' || c == '\n';
}

inline bool is_alnum(char c) {
    return isalnum(static_cast<unsigned char>(c)) != 0;
}

inline bool starts_with(const string& text, const string& prefix, size_t position = 0) {
    return text.compare(position, prefix.size(), prefix) == 0;
}

inline string trim(const string& text) {
    size_t start = 0;
    size_t end = text.size();
    while (start < end && is_space(text[start])) {
        start++;
    }
    while (end > start && is_space(text[end - 1])) {
        end--;
    }
    return text.substr(start, end - start);
}

inline string escape_html(const string& text) {
    string result;
    for (char c : text) {
        if (c == '&') {
            result += "&amp;";
        } else if (c == '<') {
            result += "&lt;";
        } else if (c == '>') {
            result += "&gt;";
        } else if (c == '"') {
            result += "&quot;";
        } else {
            result += c;
        }
    }
    return result;
}

// ---- Inline text ----

// Length of an entity such as &copy; or &#39; at this position, or 0 when it is a plain ampersand.
inline size_t entity_length(const string& text, size_t position) {
    size_t end = position + 1;
    if (end < text.size() && text[end] == '#') {
        end++;
    }
    size_t name_start = end;
    while (end < text.size() && is_alnum(text[end])) {
        end++;
    }
    if (end == name_start || end >= text.size() || text[end] != ';') {
        return 0;
    }
    return end + 1 - position;
}

// Position of the closing emphasis marker, or npos when the marker is just a character.
inline size_t find_emphasis_end(const string& text, size_t start, const string& marker) {
    size_t content = start + marker.size();
    if (content >= text.size() || is_space(text[content])) {
        return string::npos;
    }
    bool is_underscore = marker[0] == '_';
    if (is_underscore && start > 0 && is_alnum(text[start - 1])) {
        return string::npos;
    }

    size_t position = content;
    while (position < text.size()) {
        if (text[position] == '\\') {
            position += 2;
            continue;
        }
        if (text[position] == '`') {
            size_t code_end = text.find('`', position + 1);
            if (code_end != string::npos) {
                position = code_end + 1;
                continue;
            }
        }
        // While looking for a single *, step over a whole ** so bold inside italics stays intact.
        bool is_double = position + 1 < text.size() && text[position] == marker[0] && text[position + 1] == marker[0];
        if (marker.size() == 1 && is_double) {
            position += 2;
            continue;
        }
        if (starts_with(text, marker, position) && position > content && !is_space(text[position - 1])) {
            size_t after = position + marker.size();
            bool inside_word = is_underscore && after < text.size() && is_alnum(text[after]);
            if (!inside_word) {
                return position;
            }
        }
        position++;
    }
    return string::npos;
}

inline size_t find_closing(const string& text, size_t start, char open, char close) {
    int depth = 0;
    for (size_t i = start; i < text.size(); i++) {
        if (text[i] == '\\') {
            i++;
        } else if (text[i] == open) {
            depth++;
        } else if (text[i] == close) {
            depth--;
            if (depth == 0) {
                return i;
            }
        }
    }
    return string::npos;
}

inline string smart_quote(char quote, char previous, char next) {
    bool after_opening = is_space(previous) || previous == '(' || previous == '[' || previous == '{' ||
                         previous == '-' || previous == '"' || previous == '\'';
    bool opens = after_opening && !is_space(next);
    if (quote == '"') {
        return opens ? "“" : "”";
    }
    return opens ? "‘" : "’";
}

// previous is the character before this text, so quotes inside **bold** still curl the right way.
inline string render_inline(const string& text, char previous = ' ') {
    static const vector<string> emphasis_markers = {"**", "__", "~~", "*", "_"};
    static const vector<string> emphasis_tags = {"strong", "strong", "del", "em", "em"};
    static const string escapable = "\\`*_{}[]()#+-.!<>~|\"'";

    string html;
    size_t i = 0;
    while (i < text.size()) {
        char c = text[i];
        char before = i > 0 ? text[i - 1] : previous;
        char next = i + 1 < text.size() ? text[i + 1] : ' ';

        if (c == '\\' && i + 1 < text.size() && escapable.find(next) != string::npos) {
            html += escape_html(string(1, next));
            i += 2;
            continue;
        }

        if (c == '`') {
            size_t ticks = 1;
            while (i + ticks < text.size() && text[i + ticks] == '`') {
                ticks++;
            }
            size_t end = text.find(string(ticks, '`'), i + ticks);
            if (end != string::npos) {
                html += "<code>" + escape_html(trim(text.substr(i + ticks, end - i - ticks))) + "</code>";
                i = end + ticks;
                continue;
            }
        }

        bool is_image = c == '!' && next == '[';
        if (c == '[' || is_image) {
            size_t label_start = is_image ? i + 1 : i;
            size_t label_end = find_closing(text, label_start, '[', ']');
            if (label_end != string::npos && label_end + 1 < text.size() && text[label_end + 1] == '(') {
                size_t target_end = find_closing(text, label_end + 1, '(', ')');
                if (target_end != string::npos) {
                    string label = text.substr(label_start + 1, label_end - label_start - 1);
                    string target = trim(text.substr(label_end + 2, target_end - label_end - 2));
                    string title;
                    size_t title_start = target.find(" \"");
                    if (title_start != string::npos && target.back() == '"') {
                        string title_text = target.substr(title_start + 2, target.size() - title_start - 3);
                        title = " title=\"" + escape_html(title_text) + "\"";
                        target = trim(target.substr(0, title_start));
                    }
                    if (is_image) {
                        html += "<img src=\"" + escape_html(target) + "\" alt=\"" + escape_html(label) + "\"" + title + " />";
                    } else {
                        html += "<a href=\"" + escape_html(target) + "\"" + title + ">" + render_inline(label) + "</a>";
                    }
                    i = target_end + 1;
                    continue;
                }
            }
        }

        if (c == '<') {
            size_t end = text.find('>', i);
            if (end != string::npos) {
                string inside = text.substr(i + 1, end - i - 1);
                if (starts_with(inside, "http://") || starts_with(inside, "https://")) {
                    html += "<a href=\"" + escape_html(inside) + "\">" + escape_html(inside) + "</a>";
                    i = end + 1;
                    continue;
                }
                if (isalpha(static_cast<unsigned char>(next)) || next == '/' || next == '!') {
                    html += text.substr(i, end + 1 - i);
                    i = end + 1;
                    continue;
                }
            }
        }

        if (c == '&') {
            size_t length = entity_length(text, i);
            if (length > 0) {
                html += text.substr(i, length);
                i += length;
                continue;
            }
        }

        bool found_emphasis = false;
        for (size_t m = 0; m < emphasis_markers.size(); m++) {
            const string& marker = emphasis_markers[m];
            if (!starts_with(text, marker, i)) {
                continue;
            }
            size_t end = find_emphasis_end(text, i, marker);
            if (end == string::npos) {
                continue;
            }
            string inside = text.substr(i + marker.size(), end - i - marker.size());
            html += "<" + emphasis_tags[m] + ">" + render_inline(inside, before) + "</" + emphasis_tags[m] + ">";
            i = end + marker.size();
            found_emphasis = true;
            break;
        }
        if (found_emphasis) {
            continue;
        }

        if (c == '"' || c == '\'') {
            html += smart_quote(c, before, next);
            i++;
        } else if (starts_with(text, "...", i)) {
            html += "…";
            i += 3;
        } else if (starts_with(text, "---", i)) {
            html += "—";
            i += 3;
        } else if (starts_with(text, "--", i)) {
            html += "–";
            i += 2;
        } else if (starts_with(text, "  \n", i)) {
            html += "<br />\n";
            i += 3;
        } else {
            html += escape_html(string(1, c));
            i++;
        }
    }
    return html;
}

// ---- Blocks ----

// Leading tabs become spaces so that indentation can be compared as a number.
inline vector<string> split_lines(const string& text) {
    vector<string> lines;
    stringstream stream(text);
    string line;
    while (getline(stream, line)) {
        string indent;
        size_t i = 0;
        while (i < line.size() && (line[i] == ' ' || line[i] == '\t')) {
            if (line[i] == '\t') {
                indent += string(4 - indent.size() % 4, ' ');
            } else {
                indent += ' ';
            }
            i++;
        }
        lines.push_back(indent + line.substr(i));
    }
    return lines;
}

inline bool is_blank(const string& line) {
    return trim(line).empty();
}

inline size_t indent_of(const string& line) {
    size_t indent = 0;
    while (indent < line.size() && line[indent] == ' ') {
        indent++;
    }
    return indent;
}

inline bool is_rule(const string& line) {
    string marks;
    for (char c : line) {
        if (c != ' ') {
            marks += c;
        }
    }
    if (marks.size() < 3 || (marks[0] != '-' && marks[0] != '*' && marks[0] != '_')) {
        return false;
    }
    return marks == string(marks.size(), marks[0]);
}

inline size_t heading_level(const string& line) {
    size_t level = 0;
    while (level < line.size() && line[level] == '#') {
        level++;
    }
    if (level > 6 || level >= line.size() || line[level] != ' ') {
        return 0;
    }
    return level;
}

inline ListMarker find_list_marker(const string& line) {
    ListMarker marker;
    marker.indent = indent_of(line);
    if (is_rule(line)) {
        return marker;
    }

    size_t end = marker.indent;
    if (end < line.size() && (line[end] == '-' || line[end] == '*' || line[end] == '+')) {
        end++;
    } else {
        while (end < line.size() && isdigit(static_cast<unsigned char>(line[end]))) {
            end++;
        }
        if (end == marker.indent || end >= line.size() || line[end] != '.') {
            return marker;
        }
        marker.ordered = true;
        end++;
    }

    if (end >= line.size() || line[end] != ' ') {
        return marker;
    }
    while (end < line.size() && line[end] == ' ') {
        end++;
    }
    marker.found = true;
    marker.content_start = end;
    return marker;
}

// Name of the block-level HTML tag that opens this line, or empty.
inline string html_block_tag(const string& line) {
    static const vector<string> block_tags = {
        "div", "p", "h1", "h2", "h3", "h4", "h5", "h6", "ul", "ol", "table", "figure", "section",
        "article", "blockquote", "pre", "details", "iframe", "video", "audio", "script", "style", "svg"};
    if (line.empty() || line[0] != '<') {
        return "";
    }
    size_t end = 1;
    while (end < line.size() && is_alnum(line[end])) {
        end++;
    }
    string name = line.substr(1, end - 1);
    for (const string& tag : block_tags) {
        if (name == tag) {
            return tag;
        }
    }
    return "";
}

inline int count_tag(const string& line, const string& opening) {
    int count = 0;
    size_t position = line.find(opening);
    while (position != string::npos) {
        size_t after = position + opening.size();
        if (after >= line.size() || !is_alnum(line[after])) {
            count++;
        }
        position = line.find(opening, after);
    }
    return count;
}

inline bool starts_new_block(const string& line) {
    return is_blank(line) || heading_level(line) > 0 || is_rule(line) || starts_with(line, "```") ||
           line[0] == '>' || find_list_marker(line).found || !html_block_tag(line).empty();
}

// shortcut: repeated headings on one page share an id; number them if a page ever links to one.
inline string heading_id(const string& text) {
    string id;
    for (char c : text) {
        if (is_alnum(c)) {
            id += static_cast<char>(tolower(static_cast<unsigned char>(c)));
        } else if (c == ' ' || c == '-') {
            id += '-';
        } else if (c == '_') {
            id += c;
        }
    }
    return id;
}

inline string render_blocks(const vector<string>& lines);

inline string render_list(const vector<string>& lines, size_t& i) {
    ListMarker first = find_list_marker(lines[i]);
    string tag = first.ordered ? "ol" : "ul";
    string html = "<" + tag + ">\n";
    bool previous_was_loose = false;

    while (i < lines.size()) {
        ListMarker marker = find_list_marker(lines[i]);
        if (!marker.found || marker.ordered != first.ordered) {
            break;
        }

        string text = lines[i].substr(marker.content_start);
        i++;
        while (i < lines.size() && !starts_new_block(lines[i])) {
            text += "\n" + lines[i].substr(indent_of(lines[i]));
            i++;
        }

        vector<string> children;
        bool blank_after_text = i < lines.size() && is_blank(lines[i]);
        while (i < lines.size()) {
            if (is_blank(lines[i])) {
                size_t next = i;
                while (next < lines.size() && is_blank(lines[next])) {
                    next++;
                }
                if (next == lines.size() || indent_of(lines[next]) < marker.content_start) {
                    i = next;
                    break;
                }
                children.push_back("");
                i++;
                continue;
            }
            bool previous_is_text = !children.empty() && !children.back().empty();
            bool is_child = indent_of(lines[i]) >= marker.content_start;
            if (is_child) {
                children.push_back(lines[i].substr(marker.content_start));
            } else if (previous_is_text && !starts_new_block(lines[i])) {
                children.push_back(lines[i]);
            } else {
                break;
            }
            i++;
        }

        bool has_next_item = false;
        if (i < lines.size()) {
            ListMarker next_marker = find_list_marker(lines[i]);
            has_next_item = next_marker.found && next_marker.ordered == first.ordered;
        }
        bool is_loose = blank_after_text && (has_next_item || !children.empty());
        if (!has_next_item && children.empty()) {
            is_loose = previous_was_loose;
        }
        previous_was_loose = is_loose;

        string content = render_inline(trim(text));
        if (is_loose) {
            content = "<p>" + content + "</p>";
        }
        string child_html = render_blocks(children);
        if (!child_html.empty()) {
            content += "\n" + child_html;
        }
        html += "<li>" + content + "</li>\n";
    }
    return html + "</" + tag + ">\n";
}

inline string render_blocks(const vector<string>& lines) {
    string html;
    size_t i = 0;
    while (i < lines.size()) {
        const string& line = lines[i];
        if (is_blank(line)) {
            i++;
            continue;
        }

        if (starts_with(line, "```")) {
            string language = trim(line.substr(3));
            string code;
            i++;
            while (i < lines.size() && !starts_with(lines[i], "```")) {
                code += lines[i] + "\n";
                i++;
            }
            if (i == lines.size()) {
                throw runtime_error("code block is never closed: " + line);
            }
            i++;
            string attribute = language.empty() ? "" : " class=\"language-" + escape_html(language) + "\"";
            html += "<pre><code" + attribute + ">" + escape_html(code) + "</code></pre>\n";
            continue;
        }

        if (starts_with(line, "<!--")) {
            while (i < lines.size() && lines[i].find("-->") == string::npos) {
                i++;
            }
            i++;
            continue;
        }

        string tag = html_block_tag(line);
        if (!tag.empty()) {
            int depth = 0;
            do {
                if (i == lines.size()) {
                    throw runtime_error("<" + tag + "> is never closed: " + line);
                }
                depth += count_tag(lines[i], "<" + tag) - count_tag(lines[i], "</" + tag);
                html += lines[i] + "\n";
                i++;
            } while (depth > 0);
            continue;
        }

        size_t level = heading_level(line);
        if (level > 0) {
            string text = trim(line.substr(level));
            string name = "h" + to_string(level);
            html += "<" + name + " id=\"" + heading_id(text) + "\">" + render_inline(text) + "</" + name + ">\n";
            i++;
            continue;
        }

        if (is_rule(line)) {
            html += "<hr />\n";
            i++;
            continue;
        }

        if (line[0] == '>') {
            vector<string> quoted;
            while (i < lines.size() && !lines[i].empty() && lines[i][0] == '>') {
                bool has_space = lines[i].size() > 1 && lines[i][1] == ' ';
                quoted.push_back(lines[i].substr(has_space ? 2 : 1));
                i++;
            }
            html += "<blockquote>\n" + render_blocks(quoted) + "</blockquote>\n";
            continue;
        }

        if (find_list_marker(line).found) {
            html += render_list(lines, i);
            continue;
        }

        string paragraph = line;
        i++;
        while (i < lines.size() && !starts_new_block(lines[i])) {
            paragraph += "\n" + lines[i];
            i++;
        }
        html += "<p>" + render_inline(trim(paragraph)) + "</p>\n";
    }
    return html;
}

inline string render_markdown(const string& text) {
    return render_blocks(split_lines(text));
}
