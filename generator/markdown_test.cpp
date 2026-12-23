#include "markdown.hpp"

#include <iostream>

using namespace std;

int failures = 0;

void check(const string& markdown, const string& expected) {
    string actual = render_markdown(markdown);
    if (actual != expected) {
        cerr << "FAILED\n--- input\n" << markdown << "\n--- expected\n" << expected << "\n--- actual\n" << actual << "\n";
        failures++;
    }
}

int main() {
    check("it's \"fine\" & a -> b", "<p>it’s “fine” &amp; a -&gt; b</p>\n");
    check("one  \ntwo", "<p>one<br />\ntwo</p>\n");
    check("**bold:** *it* snake_case_name `a<b` 2 * 3", "<p><strong>bold:</strong> <em>it</em> snake_case_name <code>a&lt;b</code> 2 * 3</p>\n");
    check("[CV](/files/cv.pdf) ![a cat](/cat.jpg)", "<p><a href=\"/files/cv.pdf\">CV</a> <img src=\"/cat.jpg\" alt=\"a cat\" /></p>\n");
    check("## Leadership & Organizations", "<h2 id=\"leadership--organizations\">Leadership &amp; Organizations</h2>\n");
    check("intro\n1. a\n2. b", "<p>intro</p>\n<ol>\n<li>a</li>\n<li>b</li>\n</ol>\n");
    check("1. a\n\t - b\n\t\t- c\n2. d",
          "<ol>\n<li>a\n<ul>\n<li>b\n<ul>\n<li>c</li>\n</ul>\n</li>\n</ul>\n</li>\n<li>d</li>\n</ol>\n");
    check("- a\n\n- b", "<ul>\n<li><p>a</p></li>\n<li><p>b</p></li>\n</ul>\n");
    check("* a\n  * b\n\n* c", "<ul>\n<li>a\n<ul>\n<li>b</li>\n</ul>\n</li>\n<li>c</li>\n</ul>\n");
    check("<div>\n\n<div>*raw*</div>\n\n</div>\n\n- a", "<div>\n\n<div>*raw*</div>\n\n</div>\n<ul>\n<li>a</li>\n</ul>\n");
    check("```cpp\nif (a < b) {\n\n}\n```", "<pre><code class=\"language-cpp\">if (a &lt; b) {\n\n}\n</code></pre>\n");
    check("> quoted\n\n---", "<blockquote>\n<p>quoted</p>\n</blockquote>\n<hr />\n");

    if (failures > 0) {
        return 1;
    }
    cout << "markdown tests passed\n";
    return 0;
}
