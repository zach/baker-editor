#include "features.hpp"
#include "highlight.hpp"
#include "hints.hpp"

#include <doctest.h>

#include <algorithm>
#include <fstream>
#include <sstream>

using namespace baker_lsp;

namespace {

const std::string kProject = canonical_path(BAKER_LSP_TEST_DATA "/project");
const std::string kDefault = kProject + "/data/default.dta";
const std::string kLocal = kProject + "/data/local.dta";

struct Fixture {
    Setup setup;
    baker::Context ctx;
    Reference reference;
    Buffers buffers;
    std::shared_ptr<Loaded> loaded;

    explicit Fixture(const std::string& local = {}) {
        setup.project = kProject + "/baker-project.dta";
        setup.reference = kProject + "/reference.json";
        std::string error;
        REQUIRE(load_reference(ctx, setup.reference, reference, error));
        setup.objects = reference.objects;
        if (!local.empty()) buffers.set(kLocal, local);
        loaded = diagnose(setup, ctx, buffers, true).loaded;
        REQUIRE(loaded);
    }
    std::string text_of(const std::string& path) {
        std::string t;
        REQUIRE(buffers.read(path, t));
        return t;
    }
};

// The cursor is at the '|', which is taken out.
std::pair<std::string, size_t> cursor(std::string text) {
    const size_t bar = text.find('|');
    text.erase(bar, 1);
    return {text, bar};
}

std::vector<std::string> labels(const Completions& c) {
    std::vector<std::string> out;
    for (const Completion& item : c.items) out.push_back(item.label);
    return out;
}

bool has(const std::string& s, const std::string& part) {
    return s.find(part) != std::string::npos;
}

}  // namespace

TEST_CASE("the shape governing a keyed table's child") {
    Fixture f;
    const baker::shape::Shape* s = governing(f.loaded->shapes, {"units", "knight"});
    REQUIRE(s);
    CHECK(s->name.str() == "unit");
    CHECK(!governing(f.loaded->shapes, {"units"}));
    CHECK(!governing(f.loaded->shapes, {"other", "knight"}));
}

TEST_CASE("hover on a value overridden in local.dta shows both layers") {
    Fixture f("(units (knight (health 50)))\n");
    const std::string text = f.text_of(kDefault);
    const size_t at = text.find("100");
    const auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`units/knight/health`"));
    CHECK(has(h->markdown, "`int`, 1 to 1000"));
    CHECK(has(h->markdown, "| default | `100` | default.dta:5 | shadowed |"));
    CHECK(has(h->markdown, "| local | `50` | local.dta:1 | wins |"));
    CHECK(text.substr(h->begin, h->end - h->begin) == "100");
}

TEST_CASE("hover on a command's head shows the function") {
    Fixture f;
    const auto [text, at] = cursor("(start {game.sp|awn archer 1})");
    const auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "{game.spawn symbol [int]}"));
}

TEST_CASE("hover on a macro, and on nothing") {
    Fixture f;
    auto [text, at] = cursor("(units (knight (speed SPE|EDY)))");
    auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "macro `SPEEDY`"));
    std::tie(text, at) = cursor("(units  |  (knight))");
    CHECK(!hover(FileRead(text), at, *f.loaded, f.reference));
}

TEST_CASE("completion offers every field of the enclosing shape") {
    Fixture f;
    auto [text, at] = cursor("(units (archer (|");
    CHECK(labels(complete(FileRead(text), at, *f.loaded, f.reference)) ==
          std::vector<std::string>{"health", "speed"});
    std::tie(text, at) = cursor("(units (archer (he|");
    const Completions c = complete(FileRead(text), at, *f.loaded, f.reference);
    CHECK(labels(c) == std::vector<std::string>{"health"});
    CHECK(c.begin == text.size() - 2);  // replaces "he"
    CHECK(c.items[0].detail == "int");
}

TEST_CASE("completion offers functions in a command, macros as values, packs in requires") {
    Fixture f;
    auto [text, at] = cursor("(start {game.|");
    const std::vector<std::string> functions =
        labels(complete(FileRead(text), at, *f.loaded, f.reference));
    CHECK(functions == std::vector<std::string>{"game.spawn", "game.wait", "game.log", "game.later",
                                                "game.aim", "game.patrol", "game.twice"});
    std::tie(text, at) = cursor("(units (archer (speed S|");
    CHECK(labels(complete(FileRead(text), at, *f.loaded, f.reference)) ==
          std::vector<std::string>{"SPEEDY"});
    std::tie(text, at) = cursor("#pack (extra (level task) (requires |");
    CHECK(labels(complete(FileRead(text), at, *f.loaded, f.reference)) ==
          std::vector<std::string>{"core"});
    std::tie(text, at) = cursor("; (units (archer (|");
    CHECK(complete(FileRead(text), at, *f.loaded, f.reference).items.empty());
}

namespace {
const auto on_disk = [](const std::string& f) {
    std::ifstream in(f);
    return static_cast<bool>(in);
};
}  // namespace

TEST_CASE("definition: from local.dta's override to the default.dta line it shadows") {
    Fixture f("(units (knight (health 50)))\n");
    const std::string local = "(units (knight (health 50)))\n";
    const auto defs =
        definition(FileRead(local), local.find("50"), kLocal, *f.loaded, f.reference, on_disk);
    REQUIRE(defs.size() == 1);
    CHECK(defs[0].file == kDefault);
    CHECK(defs[0].line == 5);

    // And from default.dta, to the override above it.
    const std::string text = f.text_of(kDefault);
    const auto up =
        definition(FileRead(text), text.find("100"), kDefault, *f.loaded, f.reference, on_disk);
    REQUIRE(up.size() == 1);
    CHECK(up[0].file == kLocal);
    CHECK(up[0].line == 1);
}

TEST_CASE("definition: macros, script functions, packs, and files") {
    Fixture f;
    auto [text, at] = cursor("(units (knight (speed SPE|EDY)))");
    auto defs = definition(FileRead(text), at, kLocal, *f.loaded, f.reference, on_disk);
    REQUIRE(defs.size() == 1);
    CHECK(defs[0].file == kDefault);
    CHECK(defs[0].line == 10);

    std::tie(text, at) = cursor("(start {game.tw|ice 3})");
    defs = definition(FileRead(text), at, kLocal, *f.loaded, f.reference, on_disk);
    REQUIRE(defs.size() == 1);
    CHECK(defs[0].line == 11);

    std::tie(text, at) = cursor("#pack (extra (level task) (requires co|re))");
    defs = definition(FileRead(text), at, kLocal, *f.loaded, f.reference, on_disk);
    REQUIRE(defs.size() == 1);
    CHECK(defs[0].file == kProject + "/packs/game/core.dta");
    CHECK(defs[0].line == 1);

    const std::string text2 = f.text_of(kDefault);
    defs = definition(FileRead(text2), text2.find("core.dta"), kDefault, *f.loaded, f.reference,
                      on_disk);
    REQUIRE(defs.size() == 1);
    CHECK(defs[0].file == kProject + "/packs/game/core.dta");

    const std::string project = f.text_of(kProject + "/baker-project.dta");
    defs = definition(FileRead(project), project.find("data/default.dta") + 2,
                      kProject + "/baker-project.dta", *f.loaded, f.reference, on_disk);
    REQUIRE(defs.size() == 1);
    CHECK(defs[0].file == kDefault);
    CHECK(definition(FileRead(project), project.find("data/local.dta") + 2,
                     kProject + "/baker-project.dta", *f.loaded, f.reference, on_disk)
              .empty());  // not on disk
}

TEST_CASE("a call on one of the game's objects: its type's methods, and its bases'") {
    Fixture f;
    const auto [text, at] = cursor("#autorun {tower |}\n");
    const Completions c = complete(FileRead(text), at, *f.loaded, f.reference);
    CHECK(labels(c) == std::vector<std::string>{"delay_task", "cancel", "tick"});
    CHECK(c.items[0].kind == Kind::Method);
    CHECK(c.items[0].detail == "{Turret delay_task float values...}");
    const auto [typed, at2] = cursor("#autorun {tower de|}\n");
    CHECK(labels(complete(FileRead(typed), at2, *f.loaded, f.reference)) ==
          std::vector<std::string>{"delay_task"});

    // Turret's cancel, not its base's.
    const auto [call, at3] = cursor("#autorun {tower can|cel 3}\n");
    const auto h = hover(FileRead(call), at3, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "{Turret cancel int}"));
    CHECK(has(h->markdown, "Ends a task."));
    CHECK(has(h->markdown, "method of `Turret`"));
    const auto [object, at4] = cursor("#autorun {tow|er tick}\n");
    const auto o = hover(FileRead(object), at4, *f.loaded, f.reference);
    REQUIRE(o);
    CHECK(has(o->markdown, "object `tower`, which the game names: a `Turret`"));
    CHECK(has(o->markdown, "methods: `delay_task`, `cancel`, `tick`"));
    // Not an object: no methods.
    const auto [other, at5] = cursor("#autorun {game.spawn |}\n");
    const std::vector<std::string> offered =
        labels(complete(FileRead(other), at5, *f.loaded, f.reference));
    CHECK(std::find(offered.begin(), offered.end(), "delay_task") == offered.end());
}

TEST_CASE("hover names a key field's table and a curve field") {
    Fixture f(
        "#shape (tower (@at towers) (@keyed) (aim curve) (target (key_of units)))\n"
        "(towers (t1 (target knight)))\n");
    auto [text, at] = cursor("(towers (t1 (tar|get knight)))");
    auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "(key_of units)"));
    std::tie(text, at) = cursor("(towers (t1 (ai|m 0 0)))");
    h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "curve"));
}

TEST_CASE("hover on a list tweak names its elements") {
    Fixture f("(world (path (0 0) (1 1)) (spawns 3 4))\n");
    auto [text, at] = cursor("(world (pa|th (0 0) (1 1)))");
    auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`fixed-size list of 2 vec2`"));
    std::tie(text, at) = cursor("(world (spa|wns 3 4))");
    h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`list of int32`"));
}

TEST_CASE("completion offers the metadata words after a value, with their arguments") {
    Fixture f;
    auto [text, at] = cursor("(units (knight (health 100 |");
    Completions c = complete(FileRead(text), at, *f.loaded, f.reference);
    std::vector<std::string> offered = labels(c);
    CHECK(offered == std::vector<std::string>{"@range", "@step", "@kind", "@desc", "@note",
                                              "@one_of", "@group", "@was", "@id", "@aka",
                                              "SPEEDY"});
    CHECK(c.items[0].snippet == "(@range ${1:0} ${2:1})");
    CHECK(c.items[0].detail == "(@range LO HI)");
    // After the ( is typed, the word alone; not at a value's place, nor in a word's arguments.
    std::tie(text, at) = cursor("(units (knight (health 100 (@r|");
    c = complete(FileRead(text), at, *f.loaded, f.reference);
    CHECK(labels(c) == std::vector<std::string>{"@range"});
    CHECK(c.items[0].snippet == "@range ${1:0} ${2:1}");
    std::tie(text, at) = cursor("(units (knight (health |");
    CHECK(labels(complete(FileRead(text), at, *f.loaded, f.reference)) ==
          std::vector<std::string>{"SPEEDY"});
    std::tie(text, at) = cursor("(units (knight (health 100 (@range 0 |");
    CHECK(labels(complete(FileRead(text), at, *f.loaded, f.reference)) ==
          std::vector<std::string>{"SPEEDY"});
}

TEST_CASE("completion in a #shape: its words, a field's type and words, tables, a rule's") {
    Fixture f;
    const auto offered = [&f](const std::string& with_bar) {
        const auto [text, at] = cursor(with_bar);
        return labels(complete(FileRead(text), at, *f.loaded, f.reference));
    };
    CHECK(offered("#shape (tower |") == std::vector<std::string>{"@at", "@keyed", "@rule", "@desc",
                                                                 "@note", "@view", "@cxx_name"});
    CHECK(offered("#shape (tower (@at towers) (@k|") == std::vector<std::string>{"@keyed"});
    CHECK(offered("#shape (tower (aim |") ==
          std::vector<std::string>{"int", "float", "bool", "symbol", "string", "any", "curve",
                                   "list", "key_of", "asset", "unit"});
    CHECK(offered("#shape (tower (aim (|") == std::vector<std::string>{"list", "key_of", "asset"});
    CHECK(offered("#shape (tower (aim int |") ==
          std::vector<std::string>{"@range", "@step", "@kind", "@desc", "@note", "@one_of",
                                   "@optional", "@renamed_from", "@view", "@cxx", "@cxx_name",
                                   "@whole"});
    CHECK(offered("#shape (tower (aim int (@o|") ==
          std::vector<std::string>{"@one_of", "@optional"});
    CHECK(offered("#shape (tower (target (key_of |") == std::vector<std::string>{"units"});
    CHECK(offered("#shape (tower (targets (list (key_of u|") == std::vector<std::string>{"units"});
    const std::vector<std::string> elements = offered("#shape (tower (aims (list |");
    CHECK(std::find(elements.begin(), elements.end(), "list") == elements.end());
    CHECK(std::find(elements.begin(), elements.end(), "float") != elements.end());
    CHECK(offered("#shape (tower (@rule \"aims\" {> $aim 0} |") ==
          std::vector<std::string>{"@warn"});
    CHECK(offered("#shape (tower (aim int) (@rule \"aims\" {> $aim 0} (|").empty());
    CHECK(offered("#shape (tower (aim |)) (more)").size() == 11);
}

TEST_CASE("hover on a metadata word says what it does and takes") {
    Fixture f;
    auto [text, at] = cursor("(units (knight (health 100 (@ra|nge 1 1000))))");
    auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`(@range LO HI)`"));
    CHECK(text.substr(h->begin, h->end - h->begin) == "@range");
    std::tie(text, at) = cursor("(units (knight (health 100 (@rn|age 1 1000))))");
    h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "not a word Baker reads"));
    std::tie(text, at) = cursor("#shape (tower (@ke|yed) (aim (list float 2)))");
    h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`(@keyed)`"));
    std::tie(text, at) = cursor("#shape (tower (@keyed) (aim (li|st float 2)))");
    h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`(list T N)` holds exactly N"));
}

TEST_CASE("a shape by name: go to its #shape, and hover on it and on what it governs") {
    Fixture f(
        "#shape (tower (@at towers) (@keyed) (target (key_of units)) (twin unit)\n"
        "   (twins (list unit)))\n(towers (t1 (target knight)))\n");
    const std::string core = canonical_path(kProject + "/packs/game/core.dta");
    const auto goes = [&](const std::string& with_bar) {
        const auto [text, at] = cursor(with_bar);
        return definition(FileRead(text), at, kLocal, *f.loaded, f.reference, on_disk);
    };
    for (const char* at : {"#shape (tower (target (key_of un|its)))", "#shape (tower (twin un|it))",
                           "#shape (tower (twins (list un|it)))", "(explain #shape.un|it.health)",
                           "#shape (un|it (speed float))"}) {
        const std::vector<Location> to = goes(at);
        REQUIRE(to.size() == 1);
        CHECK(to[0].file == core);
        CHECK(to[0].line == 4);
    }
    CHECK(goes("#shape (tower (target (key_of wea|pons)))").empty());

    auto [text, at] = cursor("#shape (tower (target (key_of un|its)))");
    auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`#shape unit` ([core.dta:4](file://"));
    CHECK(has(h->markdown, "core.dta#L4)"));
    CHECK(has(h->markdown, "every child of `units`"));
    CHECK(has(h->markdown, "fields `health`, `speed`"));
    std::tie(text, at) = cursor("(units (kni|ght (health 100)))");
    h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "governed by `#shape unit` ([core.dta:4]("));
}

TEST_CASE("in metadata, the path is the value's it describes") {
    const auto [text, at] = cursor("(units (knight (health 100 (@range 1| 1000))))");
    CHECK(data_path_at(FileRead(text), at) == "units/knight/health");
    Fixture f;
    const auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(h->path == "units/knight/health");
}

TEST_CASE("a layer written as rows: hover on a segment shows its layers, as the nested form") {
    Fixture f("(/units.knight.health 50)\n");
    auto [text, at] = cursor("(/units.knight.hea|lth 50)");
    auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(h->path == "units/knight/health");
    CHECK(has(h->markdown, "`int`, 1 to 1000"));
    CHECK(has(h->markdown, "| default | `100` | default.dta:5 | shadowed |"));
    CHECK(has(h->markdown, "| local | `50` | local.dta:1 | wins |"));
    CHECK(text.substr(h->begin, h->end - h->begin) == "health");
    std::tie(text, at) = cursor("(/units.kni|ght.health 50)");
    h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(h->path == "units/knight");
    CHECK(has(h->markdown, "governed by `#shape unit`"));
    // The value, and definition from the row to the line it shadows.
    std::tie(text, at) = cursor("(/units.knight.health 5|0)");
    CHECK(data_path_at(FileRead(text), at) == "units/knight/health");
    const std::vector<Location> to =
        definition(FileRead(text), at, kLocal, *f.loaded, f.reference, on_disk);
    REQUIRE(to.size() == 1);
    CHECK(to[0].file == kDefault);
    CHECK(to[0].line == 5);
}

TEST_CASE("completion of a row's key: the merged tree's keys, segment by segment") {
    Fixture f("(towers (t1 (aim 0 0)))\n");
    const auto offered = [&f](const std::string& with_bar) {
        const auto [text, at] = cursor(with_bar);
        return complete(FileRead(text), at, *f.loaded, f.reference);
    };
    std::vector<std::string> top = labels(offered("(/|"));
    CHECK(std::find(top.begin(), top.end(), "units") != top.end());
    CHECK(std::find(top.begin(), top.end(), "towers") != top.end());
    CHECK(labels(offered("(/un|")) == std::vector<std::string>{"units"});
    CHECK(labels(offered("(/units.|")) == std::vector<std::string>{"knight", "archer"});
    Completions c = offered("(/units.knight.|");
    CHECK(labels(c) == std::vector<std::string>{"health", "speed"});
    CHECK(c.items[0].detail == "100");  // the value the stack has
    c = offered("(/units/knight/he| 5)");
    REQUIRE(labels(c) == std::vector<std::string>{"health"});
    CHECK(c.begin == std::string("(/units/knight/").size());  // replaces "he"
    // A shape's field the stack lacks; a key that is no record's offers nothing.
    Fixture g(
        "#shape (tower (@at towers) (@keyed) (aim (list float)) (range float))\n"
        "(towers (t1 (aim 0 0)))\n");
    const auto [text, at] = cursor("(/towers.t1.|");
    CHECK(labels(complete(FileRead(text), at, *g.loaded, g.reference)) ==
          std::vector<std::string>{"aim", "range"});
    CHECK(labels(offered("(/units.knight.health.|")).empty());
    CHECK(labels(offered("(x (/un|")).empty());  // a row is a top-level form
}

TEST_CASE("definition from a row's segment: where that key is set in the stack") {
    Fixture f("(/units.knight.health 50)\n");
    const auto [text, at] = cursor("(/units.knight.hea|lth 50)");
    const std::vector<Location> to =
        definition(FileRead(text), at, kLocal, *f.loaded, f.reference, on_disk);
    REQUIRE(to.size() == 1);
    CHECK(to[0].file == kDefault);
    CHECK(to[0].line == 5);
}

TEST_CASE("hover on an infix brace's operator shows the operator's signatures") {
    Fixture f;
    Reference r = f.reference;
    r.all.push_back(
        {"<=", {"{<= number number number...}"}, "Less than or equal", "normal", "native", {}, 0});
    auto [text, at] = cursor("(pass {2 <= $value <|= 10})");
    auto h = hover(FileRead(text), at, *f.loaded, r);
    REQUIRE(h);
    CHECK(has(h->markdown, "{<= number number number...}"));
    std::tie(text, at) = cursor("(pass {|2 <= $value <= 10})");
    CHECK(!hover(FileRead(text), at, *f.loaded, r));  // 2 is no function
}

TEST_CASE("highlighting: each operator of an infix brace is its call, its operands are not") {
    Reference r;
    r.all.push_back({"<=", {"{<= number number number...}"}, "", "normal", "native", {}, 0});
    r.all.push_back({"wheat", {"{wheat symbol symbol}"}, "", "normal", "native", {}, 0});
    const std::string text = "(pass {2 <= $value <= 10}) (r {wheat <= flour}) (p {<= 1 2})";
    const FileRead read(text);
    std::vector<std::string> functions;
    for (const SemanticToken& t : semantic_tokens(read, nullptr, r, {}))
        if (t.type == TokenType::Function)
            functions.push_back(std::to_string(t.begin) + ":" +
                                text.substr(t.begin, t.end - t.begin));
    // Both operators of the infix brace; wheat in a brace of bare symbols; a prefix head.
    CHECK(functions == std::vector<std::string>{"9:<=", "19:<=", "31:wheat", "52:<="});
}

TEST_CASE("a list's count: in its type, a hint on each value, and completed from the stack") {
    const std::string local =
        "#shape (tower (@at towers) (@keyed) (pos (list float 3)) (tags (list symbol 1 4)))\n"
        "(towers (t1 (pos 1 2) (tags a b)) (t2 (pos 1 2 3) (tags c)) (t3 (pos 4 5 6)))\n";
    Fixture f(local);
    auto [text, at] = cursor("(towers (t1 (po|s 1 2)))");
    auto h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`(list float 3)`"));
    std::tie(text, at) = cursor("(towers (t1 (ta|gs a)))");
    h = hover(FileRead(text), at, *f.loaded, f.reference);
    REQUIRE(h);
    CHECK(has(h->markdown, "`(list symbol 1 4)`"));

    std::vector<std::string> hints;
    for (const CountHint& c : count_hints(FileRead(local), *f.loaded, 1, 9))
        hints.push_back(c.label + (c.wrong ? " wrong" : ""));
    CHECK(hints == std::vector<std::string>{"2 of 3 wrong", "2 of 1 to 4", "3 of 3", "1 of 1 to 4",
                                            "3 of 3"});

    std::tie(text, at) = cursor("#shape (tower (pos (list float |");
    const Completions c = complete(FileRead(text), at, *f.loaded, f.reference);
    CHECK(labels(c) == std::vector<std::string>{"3", "2", "2 3"});  // most used first
    CHECK(c.items[0].detail == "exactly 3: 2 lists in the stack hold 3");
}
