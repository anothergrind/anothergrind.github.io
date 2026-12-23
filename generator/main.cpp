// Builds the whole website into _site/. Run it from the repository root.
#include "markdown.hpp"

#include <algorithm>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <map>

using namespace std;
namespace fs = std::filesystem;

const string SITE_TITLE = "anothergrind";
const string SITE_DESCRIPTION = "CS Student at UTD";
const string SITE_DOMAIN = "anothergrind.github.io";
const string SITE_URL = "https://" + SITE_DOMAIN;
const string AUTHOR_NAME = "Kamsi Ozorji";
const string AUTHOR_EMAIL = "kjo220000@utdallas.edu";
const string OUTPUT_FOLDER = "_site";
const size_t FEED_POST_LIMIT = 10;
const size_t DESCRIPTION_LIMIT = 160;

using Record = map<string, string>;

struct Page {
    string source;
    string slug;
    Record fields;
    map<string, vector<string>> lists;
    string url;
    string date;
    string body;
};

// ---- Files and text ----

string read_file(const fs::path& path) {
    ifstream file(path, ios::binary);
    if (!file) {
        throw runtime_error("cannot read " + path.generic_string());
    }
    string text;
    char c;
    while (file.get(c)) {
        if (c != '\r') {
            text += c;
        }
    }
    return text;
}

// "/about/" becomes about/index.html, "/404.html" stays as is and "/resume" becomes resume.html.
void write_page(const string& url, const string& text) {
    string name = url.substr(1);
    if (name.empty() || name.back() == '/') {
        name += "index.html";
    } else if (fs::u8path(name).extension().empty()) {
        name += ".html";
    }

    fs::path path = fs::path(OUTPUT_FOLDER) / fs::u8path(name);
    fs::create_directories(path.parent_path());
    ofstream file(path, ios::binary);
    file << text;
    file.close();
    if (!file) {
        throw runtime_error("cannot write " + name);
    }
}

string replace_all(string text, const string& from, const string& to) {
    size_t position = text.find(from);
    while (position != string::npos) {
        text.replace(position, from.size(), to);
        position = text.find(from, position + to.size());
    }
    return text;
}

// Permalinks may contain spaces, which links have to write as %20.
string encode_url(const string& url) {
    static const string allowed = "/-_.~:%#?=&";
    static const string hex = "0123456789ABCDEF";
    string result;
    for (char c : url) {
        if (is_alnum(c) || allowed.find(c) != string::npos) {
            result += c;
        } else {
            unsigned char byte = static_cast<unsigned char>(c);
            result += '%';
            result += hex[byte / 16];
            result += hex[byte % 16];
        }
    }
    return result;
}

string current_time(const char* format) {
    time_t now = time(nullptr);
    char text[40];
    strftime(text, sizeof(text), format, gmtime(&now));
    return text;
}

// ---- Content files ----

string unquote(const string& value) {
    if (value.size() >= 2 && (value[0] == '"' || value[0] == '\'') && value.back() == value[0]) {
        string inside = value.substr(1, value.size() - 2);
        // YAML writes an apostrophe inside single quotes as two of them.
        return value[0] == '\'' ? replace_all(inside, "''", "'") : inside;
    }
    return value;
}

void add_field(Record& record, const string& line, const string& source) {
    size_t colon = line.find(':');
    if (colon == string::npos) {
        throw runtime_error(source + ": expected \"name: value\" but found: " + line);
    }
    string value = trim(line.substr(colon + 1));
    if (!value.empty() && (value[0] == '[' || value[0] == '{' || value[0] == '|' || value == ">")) {
        throw runtime_error(source + ": put lists one per line as \"  - item\", found: " + line);
    }
    record[trim(line.substr(0, colon))] = unquote(value);
}

// Reads a data file holding a list of records, such as _data/photos.yml.
vector<Record> load_records(const string& path) {
    vector<Record> records;
    stringstream stream(read_file(path));
    string line;
    while (getline(stream, line)) {
        line = trim(line);
        if (line.empty() || line[0] == '#' || line == "main:") {
            continue;
        }
        if (starts_with(line, "- ")) {
            records.push_back(Record());
            line = trim(line.substr(2));
        }
        if (records.empty()) {
            throw runtime_error(path + ": expected the first entry to start with \"- \"");
        }
        add_field(records.back(), line, path);
    }
    return records;
}

// "2026-4-20" becomes "2026-04-20" so that dates sort as text.
string normalize_date(const string& date, const string& source) {
    int year = 0;
    int month = 0;
    int day = 0;
    if (sscanf(date.c_str(), "%d-%d-%d", &year, &month, &day) != 3 || year < 1000 || year > 9999 ||
        month < 1 || month > 12 || day < 1 || day > 31) {
        throw runtime_error(source + ": date must look like 2026-04-20, found \"" + date + "\"");
    }
    char text[40];
    snprintf(text, sizeof(text), "%04d-%02d-%02d", year, month, day);
    return text;
}

Page load_page(const fs::path& path) {
    Page page;
    page.source = path.generic_string();
    page.slug = path.stem().string();

    stringstream stream(read_file(path));
    string line;
    getline(stream, line);
    if (line != "---") {
        throw runtime_error(page.source + ": must start with a --- block");
    }

    bool closed = false;
    string name;
    while (getline(stream, line)) {
        if (line == "---") {
            closed = true;
            break;
        }
        string text = trim(line);
        if (text.empty() || text[0] == '#') {
            continue;
        }
        if (starts_with(text, "- ")) {
            page.lists[name].push_back(unquote(trim(text.substr(2))));
        } else {
            add_field(page.fields, text, page.source);
            name = trim(text.substr(0, text.find(':')));
        }
    }
    if (!closed) {
        throw runtime_error(page.source + ": the opening --- block is never closed");
    }
    while (getline(stream, line)) {
        page.body += line + "\n";
    }

    page.url = page.fields["permalink"];
    if (page.url.empty() || page.url[0] != '/') {
        throw runtime_error(page.source + ": needs a permalink starting with /");
    }
    if (page.fields["title"].empty()) {
        throw runtime_error(page.source + ": needs a title");
    }
    return page;
}

bool is_newer(const Page& a, const Page& b) {
    if (a.date != b.date) {
        return a.date > b.date;
    }
    return a.source > b.source;
}

vector<Page> load_posts() {
    vector<Page> posts;
    for (const fs::directory_entry& entry : fs::directory_iterator("_posts")) {
        Page post = load_page(entry.path());
        if (post.fields["published"] == "false") {
            continue;
        }
        post.date = normalize_date(post.fields["date"], post.source);
        // File names look like 2026-4-20-my-post, and only the part after the date is the slug.
        for (int part = 0; part < 3; part++) {
            post.slug = post.slug.substr(post.slug.find('-') + 1);
        }
        posts.push_back(post);
    }
    sort(posts.begin(), posts.end(), is_newer);
    return posts;
}

vector<Page> load_pages() {
    vector<Page> pages;
    pages.push_back(load_page("index.md"));
    for (const fs::directory_entry& entry : fs::directory_iterator("_pages")) {
        Page page = load_page(entry.path());
        if (page.fields["layout"] != "default" || page.fields["published"] == "false") {
            cout << "skipped " << page.source << "\n";
            continue;
        }
        pages.push_back(page);
    }
    return pages;
}

// ---- HTML ----

string render_layout(const Page& page, const string& description, const string& content,
                          const vector<Record>& navigation) {
    string title = escape_html(page.fields.at("title"));
    string links;
    for (const Record& item : navigation) {
        string url = item.at("url");
        bool is_active = page.url == url || (url != "/" && page.url.find(url) != string::npos);
        string active = is_active ? " class=\"active\"" : "";
        links += "        <a href=\"" + encode_url(url) + "\"" + active + ">" + escape_html(item.at("title")) + "</a>\n";
    }

    return R"(<!DOCTYPE html>
<html lang="en">
<head>
  <meta charset="UTF-8">
  <meta name="viewport" content="width=device-width, initial-scale=1.0">
  <meta name="description" content=")" + escape_html(description) + R"(">
  <title>)" + title + " | " + SITE_TITLE + R"(</title>
  <link rel="stylesheet" href="https://cdn.jsdelivr.net/gh/dreampulse/computer-modern-web-font@master/fonts.css">
  <link rel="stylesheet" href="/assets/css/style.css">
  <link rel="icon" href="/images/favicon.ico" type="image/x-icon">
  <link type="application/atom+xml" rel="alternate" href=")" + SITE_URL + R"(/feed.xml" title=")" + SITE_TITLE + R"(" />
</head>
<body>
  <div class="wrapper">
    <aside class="sidebar">
      <h1 class="page-title">)" + title + R"(</h1>
      <nav>
)" + links + R"(      </nav>
    </aside>
    <main class="content">
)" + content + R"(    </main>
  </div>
  <footer class="site-footer">
    <span>)" + SITE_DOMAIN + R"(</span>
    <span>&copy; )" + current_time("%Y") + " " + AUTHOR_NAME + R"(</span>
  </footer>
</body>
</html>
)";
}

string render_post_list(const vector<Page>& posts) {
    string html = "<ul class=\"post-list\">\n";
    for (const Page& post : posts) {
        html += "  <li>\n    <a href=\"" + encode_url(post.url) + "\"><span class=\"date\">[" + post.date + "]</span> " +
                escape_html(post.fields.at("title")) + "</a>\n  </li>\n";
    }
    return html + "</ul>\n";
}

string render_photos() {
    vector<Record> photos = load_records("_data/photos.yml");
    if (photos.empty()) {
        return "<p class=\"photo-empty\">Nothing up yet.</p>\n";
    }

    string html = "<p class=\"photo-intro\">Click any photo to view it full size.</p>\n\n<div class=\"photo-grid\">\n";
    for (Record& photo : photos) {
        if (photo["file"].empty() || photo["alt"].empty()) {
            throw runtime_error("_data/photos.yml: every photo needs a file and an alt");
        }
        string url = "/images/photos/" + encode_url(photo["file"]);
        html += "  <figure class=\"photo\">\n";
        html += "    <a href=\"" + url + "\" target=\"_blank\" rel=\"noopener\">\n";
        html += "      <img src=\"" + url + "\" alt=\"" + escape_html(photo["alt"]) + "\" loading=\"lazy\" />\n";
        html += "    </a>\n";

        string details = escape_html(photo["location"]);
        if (!details.empty() && !photo["date"].empty()) {
            details += " &middot; ";
        }
        details += escape_html(photo["date"]);

        if (!photo["caption"].empty() || !details.empty()) {
            html += "    <figcaption>\n";
            if (!photo["caption"].empty()) {
                html += "      <span class=\"photo-caption\">" + escape_html(photo["caption"]) + "</span>\n";
            }
            if (!details.empty()) {
                html += "      <span class=\"photo-meta\">" + details + "</span>\n";
            }
            html += "    </figcaption>\n";
        }
        html += "  </figure>\n";
    }
    return html + "</div>\n";
}

// The first paragraph as plain text on one line.
string make_summary(const string& body) {
    string text = body.substr(body.find_first_not_of('\n') == string::npos ? 0 : body.find_first_not_of('\n'));
    string html = render_markdown(text.substr(0, text.find("\n\n")));

    string plain;
    bool inside_tag = false;
    for (char c : html) {
        if (c == '<') {
            inside_tag = true;
        } else if (c == '>') {
            inside_tag = false;
        } else if (!inside_tag) {
            bool is_repeated_space = is_space(c) && (plain.empty() || plain.back() == ' ');
            if (!is_repeated_space) {
                plain += is_space(c) ? ' ' : c;
            }
        }
    }
    plain = replace_all(plain, "&lt;", "<");
    plain = replace_all(plain, "&gt;", ">");
    plain = replace_all(plain, "&quot;", "\"");
    return trim(replace_all(plain, "&amp;", "&"));
}

// Counts characters rather than bytes so that a curly quote is never cut in half.
string shorten(const string& text, size_t limit) {
    size_t characters = 0;
    size_t cut = 0;
    for (size_t i = 0; i < text.size(); i++) {
        bool starts_character = (static_cast<unsigned char>(text[i]) & 0xC0) != 0x80;
        if (!starts_character) {
            continue;
        }
        if (characters == limit - 3) {
            cut = i;
        }
        characters++;
    }
    if (characters <= limit) {
        return text;
    }
    return text.substr(0, cut) + "...";
}

string render_redirect(const string& target) {
    string url = SITE_URL + encode_url(target);
    return R"(<!DOCTYPE html>
<html lang="en-US">
  <meta charset="utf-8">
  <title>Redirecting&hellip;</title>
  <link rel="canonical" href=")" + url + R"(">
  <meta http-equiv="refresh" content="0; url=)" + url + R"(">
  <meta name="robots" content="noindex">
  <h1>Redirecting&hellip;</h1>
  <a href=")" + url + R"(">Click here if you are not redirected.</a>
</html>
)";
}

// ---- Feed and sitemap ----

string render_feed(const vector<Page>& posts) {
    string author = "<author><name>" + AUTHOR_NAME + "</name><email>" + AUTHOR_EMAIL + "</email></author>";
    string xml = R"(<?xml version="1.0" encoding="utf-8"?>
<feed xmlns="http://www.w3.org/2005/Atom">
<link href=")" + SITE_URL + R"(/feed.xml" rel="self" type="application/atom+xml" />
<link href=")" + SITE_URL + R"(/" rel="alternate" type="text/html" />
<updated>)" + current_time("%Y-%m-%dT%H:%M:%S+00:00") + "</updated>\n<id>" + SITE_URL + "/feed.xml</id>\n";
    xml += "<title type=\"html\">" + SITE_TITLE + "</title>\n<subtitle>" + SITE_DESCRIPTION + "</subtitle>\n" + author + "\n";

    for (size_t i = 0; i < posts.size() && i < FEED_POST_LIMIT; i++) {
        const Page& post = posts[i];
        // Readers use the id to tell which posts are new, so changing its form would show old posts as new.
        string url_folder = post.url.substr(0, post.url.rfind('/', post.url.size() - 2));
        string id = SITE_URL + encode_url(url_folder + "/" + post.slug);
        string url = SITE_URL + encode_url(post.url);
        string title = escape_html(post.fields.at("title"));
        string time = post.date + "T00:00:00+00:00";

        xml += "<entry>\n<title type=\"html\">" + escape_html(title) + "</title>\n";
        xml += "<link href=\"" + url + "\" rel=\"alternate\" type=\"text/html\" title=\"" + title + "\" />\n";
        xml += "<published>" + time + "</published>\n<updated>" + time + "</updated>\n<id>" + id + "</id>\n";
        xml += "<content type=\"html\" xml:base=\"" + url + "\">" + escape_html(render_markdown(post.body)) + "</content>\n";
        xml += author + "\n";
        if (post.lists.count("tags") > 0) {
            for (const string& tag : post.lists.at("tags")) {
                xml += "<category term=\"" + escape_html(tag) + "\" />\n";
            }
        }
        xml += "<summary type=\"html\">" + escape_html(escape_html(make_summary(post.body))) + "</summary>\n</entry>\n";
    }
    return xml + "</feed>\n";
}

string sitemap_entry(const string& url, const string& date) {
    string xml = "<url>\n<loc>" + SITE_URL + escape_html(encode_url(url)) + "</loc>\n";
    if (!date.empty()) {
        xml += "<lastmod>" + date + "T00:00:00+00:00</lastmod>\n";
    }
    return xml + "</url>\n";
}

string render_sitemap(const vector<Page>& pages, const vector<Page>& posts) {
    string xml = "<?xml version=\"1.0\" encoding=\"UTF-8\"?>\n"
                      "<urlset xmlns=\"http://www.sitemaps.org/schemas/sitemap/0.9\">\n";
    for (const Page& post : posts) {
        xml += sitemap_entry(post.url, post.date);
    }
    for (const Page& page : pages) {
        bool is_hidden = page.fields.count("sitemap") > 0 && page.fields.at("sitemap") == "false";
        if (!is_hidden) {
            xml += sitemap_entry(page.url, "");
        }
    }
    for (const fs::directory_entry& entry : fs::directory_iterator("files")) {
        if (entry.path().extension() == ".pdf") {
            xml += sitemap_entry("/files/" + entry.path().filename().u8string(), "");
        }
    }
    return xml + "</urlset>\n";
}

// ---- Build ----

void build_site() {
    // The output folder gets deleted below, so make sure this really is the website's folder.
    if (!fs::exists("index.md") || !fs::exists("_posts") || !fs::exists("_pages")) {
        throw runtime_error("run this from the root of the website repository");
    }

    vector<Record> navigation = load_records("_data/navigation.yml");
    vector<Page> posts = load_posts();
    vector<Page> pages = load_pages();

    fs::remove_all(OUTPUT_FOLDER);
    fs::create_directories(OUTPUT_FOLDER);
    for (const string folder : {"assets", "files", "images"}) {
        fs::copy(folder, fs::path(OUTPUT_FOLDER) / folder, fs::copy_options::recursive);
    }

    for (const Page& post : posts) {
        string description = shorten(make_summary(post.body), DESCRIPTION_LIMIT);
        string content = "<p class=\"post-date\">" + post.date + "</p>\n" + render_markdown(post.body);
        write_page(post.url, render_layout(post, description, content, navigation));
    }

    for (const Page& page : pages) {
        string body = replace_all(page.body, "{{ posts }}", render_post_list(posts));
        body = replace_all(body, "{{ photos }}", render_photos());
        write_page(page.url, render_layout(page, SITE_DESCRIPTION, render_markdown(body), navigation));
        if (page.lists.count("redirect_from") > 0) {
            for (const string& old_url : page.lists.at("redirect_from")) {
                write_page(old_url, render_redirect(page.url));
            }
        }
    }

    write_page("/feed.xml", render_feed(posts));
    write_page("/sitemap.xml", render_sitemap(pages, posts));
    write_page("/robots.txt", "Sitemap: " + SITE_URL + "/sitemap.xml\n");
    cout << "built " << pages.size() << " pages and " << posts.size() << " posts into " << OUTPUT_FOLDER << "\n";
}

int main() {
    try {
        build_site();
    } catch (const exception& error) {
        cerr << "error: " << error.what() << "\n";
        return 1;
    }
    return 0;
}
