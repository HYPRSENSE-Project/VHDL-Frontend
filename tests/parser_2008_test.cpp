// SPDX-License-Identifier: MIT
// IEEE 1076-2008 M0-M2: independent lexer, grammar, AST and selected S oracles.
#include "parser_2008_cases.h"
#include "parser_2008_m2.h"
#include <algorithm>
#include <ast_helper.h>
#include <catch2/catch_test_macros.hpp>
#include <cctype>
#include <elaborator.h>
#include <fstream>
#include <iterator>
#include <parser.h>
#include <sstream>
#include <type_traits>
#include <validator.h>

namespace {
using namespace vhdl_antlr;
const std::filesystem::path& fixture_root() {
    static const auto path = std::filesystem::path(__FILE__).parent_path() / "inputs/parser_2008";
    return path;
}

std::string read_source(const std::filesystem::path& path) {
    std::ifstream input(path, std::ios::binary);
    if(!input)
        throw std::runtime_error("Missing parser fixture: " + path.string());
    return {std::istreambuf_iterator<char>(input), std::istreambuf_iterator<char>()};
}
struct diagnostic {
    size_t line, column;
    std::string source, token, message;
};
struct collector : antlr4::BaseErrorListener {
    std::vector<diagnostic> errors;
    void syntaxError(antlr4::Recognizer* recognizer, antlr4::Token* token, size_t line, size_t column, const std::string& message,
                     std::exception_ptr) override {
        errors.push_back({line, column, recognizer->getInputStream()->getSourceName(), token ? token->getText() : "", message});
    }
};

template <class T> std::string node_kind(T* node) {
    REQUIRE(node != nullptr);
// Multiple AST types intentionally share the same display name.
// NOLINTBEGIN(bugprone-branch-clone)
#define KIND(Type, Name)                                                                                                                   \
    if constexpr(std::is_same_v<T, ast::Type>)                                                                                             \
        return Name;                                                                                                                       \
    else
    KIND(configuration_declaration, "configuration")
    KIND(subprogram_declaration, "subprogram")
    KIND(subprogram_body, "subprogram_body")
    KIND(subprogram_instantiation_declaration, "subprogram_instantiation")
    KIND(package_instantiation_declaration, "package_instantiation")
    KIND(alias_declaration, "alias")
    KIND(attribute_declaration, "attribute")
    KIND(attribute_specification, "attribute_specification")
    KIND(configuration_specification, "configuration_specification")
    KIND(disconnection_specification, "disconnection_specification")
    KIND(group_declaration, "group")
    KIND(group_template_declaration, "group_template")
    KIND(component_declaration, "component")
    KIND(block_statement, "block")
    KIND(procedure_call_statement, "call")
    KIND(next_statement, "next")
    KIND(exit_statement, "exit")
    KIND(return_statement, "return")
    KIND(null_statement, "null")
    KIND(library_clause, "library")
    KIND(use_clause, "use")
    KIND(context_reference, "context_ref")
    KIND(entity_declaration, "entity")
    KIND(architecture_body, "architecture")
    KIND(package_declaration, "package")
    KIND(package_body, "package_body")
    KIND(context_declaration, "context")
    KIND(signal_declaration, "signal")
    KIND(constant_declaration, "constant")
    KIND(variable_declaration, "variable")
    KIND(type_declaration, "type")
    KIND(subtype_declaration, "subtype")
    KIND(file_declaration, "file")
    KIND(process_statement, "process")
    KIND(concurrent_procedure_call_statement, "call")
    KIND(concurrent_assertion_statement, "assertion")
    KIND(concurrent_signal_assignment_any, "assignment")
    KIND(concurrent_selected_signal_assignment, "selected_assignment")
    KIND(for_generate_statement, "for_generate")
    KIND(if_generate_statement, "if_generate")
    KIND(case_generate_statement, "case_generate")
    KIND(component_instantiation_statement, "instance")
    KIND(wait_statement, "wait")
    KIND(assertion_statement, "assertion")
    KIND(report_statement, "report")
    KIND(simple_waveform_assignment, "waveform")
    KIND(conditional_waveform_assignment, "conditional_waveform")
    KIND(selected_waveform_assignment, "selected_waveform")
    KIND(simple_force_assignment, "force")
    KIND(conditional_force_assignment, "conditional_force")
    KIND(selected_force_assignment, "selected_force")
    KIND(simple_release_assignment, "release")
    KIND(simple_variable_assignment, "variable")
    KIND(conditional_variable_assignment, "conditional_variable")
    KIND(selected_variable_assignment, "selected_variable")
    KIND(if_statement, "if") KIND(case_statement, "case") KIND(loop_statement, "loop") {
        FAIL("No test kind mapping for this AST variant");
        return {};
    }
#undef KIND
    // NOLINTEND(bugprone-branch-clone)
}
template <class Range, class Fn> std::string joined(const Range& range, Fn fn) {
    std::string result;
    for(auto const& item : range) {
        if(!result.empty())
            result += ',';
        result += fn(item);
    }
    return result;
}
template <class Variant> std::string kind(const Variant& item) {
    return std::visit([](auto* ptr) { return node_kind(ptr); }, item);
}
template <class T> T* unit(ast::design_file* df) {
    for(auto& u : df->units)
        if(auto p = std::get_if<T*>(&u)) {
            REQUIRE(*p);
            return *p;
        }
    FAIL("Expected design unit is missing");
    return nullptr;
}
ast::architecture_body* architecture(ast::design_file* df) { return unit<ast::architecture_body>(df); }
ast::process_statement* process(ast::design_file* df) {
    auto* a = architecture(df);
    REQUIRE(a->concurrent_statements.size() == 1);
    auto p = std::get_if<ast::process_statement*>(&a->concurrent_statements.front()->statement);
    REQUIRE(p);
    REQUIRE(*p);
    return *p;
}
ast::expression_item rhs(ast::sequential_statement* statement) {
    auto p = std::get_if<ast::simple_variable_assignment*>(&statement->stmt);
    REQUIRE(p);
    REQUIRE(*p);
    return (*p)->value;
}
std::string shape(ast::expression_item);
std::string shape(ast::simple_expression*);
std::string shape(ast::name_node* n) {
    REQUIRE(n);
    if(n->kind == ast::name_kind_e::CALL) {
        REQUIRE(n->prefix);
        REQUIRE(n->arguments);
        return "call(" + shape(n->prefix) + "," + std::to_string(n->arguments->associations.size()) + ")";
    }
    return ast::detail::to_string(n);
}
std::string shape(ast::literal_node* n) {
    REQUIRE(n);
    return n->text;
}
std::string shape(ast::aggregate* n) {
    REQUIRE(n);
    auto content = joined(n->elem_assoc, [](auto* e) {
        REQUIRE(e);
        return shape(e->expr);
    });
    return (n->elem_assoc.size() == 1 && n->elem_assoc.front()->choices.empty() ? "group(" : "aggregate(") + content + ")";
}
std::string shape(ast::qualified_expression* n) {
    REQUIRE(n);
    REQUIRE(n->type);
    return "qualified(" + ast::detail::to_string(n->type) + "," + shape(n->aggr) + ")";
}
std::string shape(ast::allocator* n) {
    REQUIRE(n);
    if(n->qe)
        return "new(" + shape(n->qe) + ")";
    REQUIRE(n->si);
    // Use the independently checked subtype snapshot for nested constraints.
    return "new(" + ast::detail::to_string(n->si) + ")";
}
std::string shape(ast::simple_expression* n) {
    REQUIRE(n);
    using K = ast::simple_expression_kind_e;
    auto op = std::string(ast::detail::to_string(n->op));
    auto primary = [](const ast::primary_item& p) { return std::visit([](auto* v) { return shape(v); }, p); };
    switch(n->kind) {
    case K::PRIMARY:
        return primary(n->first_primary);
    case K::POWER:
        return "**(" + primary(n->first_primary) + "," + primary(n->secondary_primary) + ")";
    case K::PREFIX:
        if(n->op == ast::operation_kind_e::SIGN_PLUS || n->op == ast::operation_kind_e::SIGN_MINUS)
            op = "sign" + op;
        return op + "(" + shape(n->operand) + ")";
    case K::MUL_DIV:
    case K::ADD_SUB:
        return op + "(" + shape(n->lhs) + "," + shape(n->rhs) + ")";
    default:
        FAIL("Unexpected raw expression");
        return {};
    }
}
std::string shape(ast::binary_expression* n) {
    REQUIRE(n);
    return std::string(ast::detail::to_string(n->op)) + "(" + shape(n->lhs) + "," + shape(n->rhs) + ")";
}
std::string shape(ast::conditional_primary* n) {
    REQUIRE(n);
    return "?"
           "?(" +
           std::visit([](auto* p) { return shape(p); }, n->prim) + ")";
}
std::string shape(ast::expression_item e) {
    return std::visit([](auto* n) { return shape(n); }, e);
}
bool present(ast::expression_item e) {
    return std::visit([](auto* n) { return n != nullptr; }, e);
}

std::string ast_observation(ast::design_file* df, const std::string& key) {
    if(key.rfind("m2:", 0) == 0)
        return parser_2008_m2_observation(df, key.substr(3));
    if(key == "units")
        return joined(df->units, [](const auto& u) { return kind(u); });
    if(key == "entity-declarations")
        return std::to_string(unit<ast::entity_declaration>(df)->entity_declarative_items.size());
    if(key == "interfaces") {
        auto e = unit<ast::entity_declaration>(df);
        return std::to_string(e->generic_list.size()) + "," + std::to_string(e->port_list.size());
    }
    if(key == "declarations")
        return joined(architecture(df)->block_declarative_items, [](const auto& d) { return kind(d); });
    if(key == "concurrent")
        return joined(architecture(df)->concurrent_statements, [](auto* s) {
            REQUIRE(s);
            return kind(s->statement);
        });
    if(key == "sequential")
        return joined(process(df)->sequential_statements, [](auto* s) {
            REQUIRE(s);
            return kind(s->stmt);
        });
    if(key == "rhs") {
        auto p = process(df);
        REQUIRE(p->sequential_statements.size() == 1);
        return shape(rhs(p->sequential_statements.front()));
    }
    if(key == "names")
        return joined(process(df)->sequential_statements, [](auto* s) {
            auto e = std::get<ast::simple_expression*>(rhs(s));
            REQUIRE(e);
            auto n = std::get<ast::name_node*>(e->first_primary);
            REQUIRE(n);
            switch(n->kind) {
            case ast::name_kind_e::SELECTED:
                REQUIRE(n->prefix);
                return std::string("selected");
            case ast::name_kind_e::SLICE:
                REQUIRE(n->slice);
                REQUIRE(n->slice->range);
                return std::string("slice");
            case ast::name_kind_e::ATTRIBUTE:
                REQUIRE(n->attribute);
                return std::string("attribute");
            default:
                FAIL("Unexpected name kind");
                return std::string{};
            }
        });
    if(key == "process") {
        auto p = process(df);
        return std::to_string(p->postponed) + "," + std::to_string(p->sensitivity_all) + "," + std::to_string(p->sensitivity_list.size());
    }
    if(key == "wait") {
        auto p = process(df);
        REQUIRE(p->sequential_statements.size() == 1);
        auto w = std::get<ast::wait_statement*>(p->sequential_statements[0]->stmt);
        REQUIRE(w);
        return std::to_string(w->sensitivity_list.size()) + "," + (present(w->condition_clause) ? "true" : "false") + "," +
               (present(w->timeout_clause) ? "true" : "false");
    }
    auto a = architecture(df);
    REQUIRE(a->concurrent_statements.size() == 1);
    auto statement = a->concurrent_statements.front()->statement;
    if(key == "instance") {
        auto i = std::get<ast::component_instantiation_statement*>(statement);
        REQUIRE(i);
        std::string type = i->unit_kind == ast::instantiated_unit_kind_e::ENTITY          ? "entity"
                           : i->unit_kind == ast::instantiated_unit_kind_e::CONFIGURATION ? "configuration"
                                                                                          : "component";
        return type + "," + std::to_string(i->generic_map.size()) + "," + std::to_string(i->port_map.size());
    }
    if(key == "generate") {
        auto g = std::get<ast::if_generate_statement*>(statement);
        REQUIRE(g);
        REQUIRE_FALSE(g->clauses.empty());
        return std::to_string(g->clauses.size()) + "," + std::to_string(g->has_else) + "," +
               std::to_string(g->clauses[0]->body.block_declarative_items.size());
    }
    if(key == "case-generate") {
        auto g = std::get<ast::case_generate_statement*>(statement);
        REQUIRE(g);
        return std::to_string(g->alternatives.size());
    }
    FAIL("Unknown AST oracle key: " + key);
    return {};
}
void check_ast(ast::design_file* df, const parser_2008_case& c, const std::string& source_name) {
    REQUIRE(df);
    REQUIRE(df->file == source_name);
    REQUIRE(df->line >= 1);
    REQUIRE(df->col >= 1);
    REQUIRE(df->lib_name == "work");
    REQUIRE_FALSE(df->units.empty());
    std::string oracle(c.ast);
    auto eq = oracle.find('=');
    REQUIRE(eq != std::string::npos);
    CHECK(ast_observation(df, oracle.substr(0, eq)) == oracle.substr(eq + 1));
}
void check_diagnostic(const collector& errors, const parser_2008_case& c) {
    REQUIRE_FALSE(errors.errors.empty());
    const auto& d = errors.errors.front();
    CAPTURE(d.message, d.token);
    CHECK(d.source == c.source);
    CHECK(d.line == c.error_line);
    CHECK(d.column == c.error_column);
    if(*c.error_token)
        CHECK(d.token == c.error_token);
}
} // namespace

TEST_CASE("VHDL2008 catalog: lexer and grammar phases", "[VHDL2008][catalog][lexer][grammar]") {
    for(const auto& c : parser_2008_cases) {
        DYNAMIC_SECTION(c.id << " / L,G") {
            auto source = read_source(fixture_root() / c.source);
            antlr4::ANTLRInputStream input(source);
            input.name = c.source;
            vhdlLexer lexer(&input);
            collector lex_errors;
            lexer.removeErrorListeners();
            lexer.addErrorListener(&lex_errors);
            antlr4::CommonTokenStream tokens(&lexer);
            tokens.fill();
            if(std::string(c.lex) == "reject") {
                check_diagnostic(lex_errors, c);
                continue;
            }
            REQUIRE(lex_errors.errors.empty());
            std::istringstream wanted(c.tokens);
            std::string token;
            while(wanted >> token) {
                bool found = false;
                for(auto* t : tokens.getTokens()) {
                    if(std::string(lexer.getVocabulary().getSymbolicName(t->getType())) + ":" + t->getText() == token)
                        found = true;
                }
                INFO("Expected token " << token);
                CHECK(found);
            }
            tokens.seek(0);
            vhdlParser grammar(&tokens);
            collector errors;
            grammar.removeErrorListeners();
            grammar.addErrorListener(&errors);
            REQUIRE_NOTHROW(grammar.design_file());
            if(std::string(c.grammar) == "reject") {
                check_diagnostic(errors, c);
                continue;
            }
            REQUIRE(errors.errors.empty());
            CHECK(tokens.LA(1) == antlr4::Token::EOF);
        }
    }
}

TEST_CASE("VHDL2008 catalog: public AST and diagnostic phases", "[VHDL2008][catalog][ast][diagnostics]") {
    for(const auto& c : parser_2008_cases) {
        DYNAMIC_SECTION(c.id << " / A,file,string") {
            parser::parser from_string, from_file;
            const auto path = fixture_root() / c.source;
            const auto source = read_source(path);
            if(std::string(c.grammar) == "accept") {
                auto df = from_string.parse_str(source, parser::encoding::UTF_8, "work", c.source);
                check_ast(df, c, c.source);
                auto ff = from_file.parse_file(path, parser::encoding::UTF_8, "work");
                check_ast(ff, c, path.string());
                continue;
            }
            REQUIRE_THROWS_AS(from_string.parse_str(source, parser::encoding::UTF_8, "work", c.source), parser::parse_exception);
            const auto& errors = from_string.syntaxErrLogger.errors();
            REQUIRE_FALSE(errors.empty());
            CHECK(errors.front().filename == c.source);
            CHECK(errors.front().line == c.error_line);
            CHECK(errors.front().charPosition == c.error_column);
            CHECK(errors.front().error_kind == ast::error_data::SYNTAXERROR);
            REQUIRE_THROWS_AS(from_file.parse_file(path, parser::encoding::UTF_8, "work"), parser::parse_exception);
            REQUIRE_FALSE(from_file.syntaxErrLogger.errors().empty());
            CHECK(from_file.syntaxErrLogger.errors().front().filename == path.string());
        }
    }
}

TEST_CASE("VHDL2008 static boundary is distinct from grammar acceptance", "[VHDL2008][P0][semantic]") {
    for(const auto& c : parser_2008_cases)
        if(std::string(c.semantic) == "reject-unresolved") {
            DYNAMIC_SECTION(c.id << " / S") {
                parser::parser parser;
                auto files = parser.create_std_packages();
                auto df = parser.parse_str(read_source(fixture_root() / c.source), parser::encoding::UTF_8, "work", c.source);
                REQUIRE(df);
                files.push_back(df);
                vhdl_fe::elaborator elab(parser);
                elab.add_design_files(files);
                elab.resolve_references();
                auto diagnostics = vhdl_fe::validate_resolved_ast({df});
                CHECK(std::any_of(diagnostics.begin(), diagnostics.end(),
                                  [](const auto& d) { return d.message == "unresolved name: missing_signal"; }));
            }
        }
}

TEST_CASE("VHDL2008 parser reuse isolates diagnostics and preserves successful ASTs", "[VHDL2008][P0][lifecycle]") {
    parser::parser parser;
    auto first = parser.parse_str("entity first is end;", parser::encoding::UTF_8, "alpha", "first.vhd");
    REQUIRE(first);
    REQUIRE(first->lib_name == "alpha");
    for(int attempt = 0; attempt < 2; ++attempt) {
        const std::string name = "bad" + std::to_string(attempt) + ".vhd";
        REQUIRE_THROWS_AS(parser.parse_str("entity broken end;", parser::encoding::UTF_8, "bad", name), parser::parse_exception);
        REQUIRE_FALSE(parser.syntaxErrLogger.errors().empty());
        CHECK(parser.syntaxErrLogger.errors().front().filename == name);
    }
    parser.syntaxErrLogger.error_prefix = "old-prefix";
    auto next = parser.parse_str("entity next_one is end;", parser::encoding::UTF_8, "beta", "next.vhd");
    REQUIRE(next);
    CHECK(next->lib_name == "beta");
    CHECK(parser.syntaxErrLogger.errors().empty());
    CHECK(parser.syntaxErrLogger.error_prefix.empty());
    CHECK(unit<ast::entity_declaration>(first)->identifier == "first");
    CHECK(first->file == "first.vhd");
    CHECK(first->lib_name == "alpha");
    parser::parser independent;
    REQUIRE(independent.parse_str("entity e is end;", parser::encoding::UTF_8, "work"));
}

TEST_CASE("VHDL2008 every reserved word rejects basic names and permits escaped names", "[VHDL2008][P0][keywords]") {
    // Independent LRM 15.10 inventory: do not derive expected words from the lexer.
    std::istringstream words(
        "abs access after alias all and architecture array assert assume assume_guarantee attribute begin block body buffer bus "
        "case component configuration constant context cover default disconnect downto else elsif end entity exit fairness file for force "
        "function "
        "generate generic group guarded if impure in inertial inout is label library linkage literal loop map mod nand new next nor not "
        "null "
        "of on open or others out package parameter port postponed procedure process property protected pure range record register reject "
        "release "
        "rem report restrict restrict_guarantee return rol ror select sequence severity signal shared sla sll sra srl strong subtype then "
        "to transport "
        "type unaffected units until use variable vmode vprop vunit wait when while with xnor xor");
    std::string word;
    size_t count = 0;
    while(words >> word) {
        ++count;
        DYNAMIC_SECTION(word) {
            for(int form = 0; form < 3; ++form) {
                std::string spelling = word;
                for(size_t i = 0; i < spelling.size(); ++i)
                    if(form == 1 || (form == 2 && i % 2 == 0))
                        spelling[i] = static_cast<char>(std::toupper(static_cast<unsigned char>(spelling[i])));
                antlr4::ANTLRInputStream input(spelling);
                vhdlLexer lexer(&input);
                auto token = lexer.nextToken();
                std::string expected = "KW_" + word;
                std::transform(expected.begin(), expected.end(), expected.begin(), [](unsigned char ch) { return std::toupper(ch); });
                CHECK(lexer.getVocabulary().getSymbolicName(token->getType()) == expected);
                parser::parser parser;
                REQUIRE_THROWS_AS(parser.parse_str("entity e is signal " + spelling + " : bit; end;", parser::encoding::UTF_8, "work"),
                                  parser::parse_exception);
            }
            parser::parser parser;
            auto* escaped = parser.parse_str("entity e is signal \\" + word + "\\ : bit; end;", parser::encoding::UTF_8, "work");
            REQUIRE(escaped);
            CHECK(unit<ast::entity_declaration>(escaped)->entity_declarative_items.size() == 1);
            REQUIRE(parser.parse_str("entity e is signal " + word + "_suffix : bit; end;", parser::encoding::UTF_8, "work"));
        }
    }
    CHECK(count == 115);
}

TEST_CASE("VHDL2008 compound delimiters use longest match and require adjacency", "[VHDL2008][P0][lexer]") {
    const std::pair<const char*, const char*> delimiters[] = {
        {"&", "AMPERSAND"},    {"'", "APOSTROPHE"}, {"(", "LPAREN"},      {")", "RPAREN"},       {"*", "MUL"},        {"+", "PLUS"},
        {",", "COMMA"},        {"-", "MINUS"},      {".", "DOT"},         {"/", "DIV"},          {":", "COLON"},      {";", "SEMI"},
        {"<", "LT"},           {"=", "EQ"},         {">", "GT"},          {"|", "BAR"},          {"[", "LSQUARE_BR"}, {"]", "RSQUARE_BR"},
        {"?", "QUESTIONMARK"}, {"=>", "ARROW"},     {"**", "DOUBLESTAR"}, {":=", "VARASGN"},     {"/=", "NE"},        {">=", "GE"},
        {"<=", "CONASGN"},     {"<>", "BOX"},       {"<<", "SHIFT_LEFT"}, {">>", "SHIFT_RIGHT"}, {"??", "COND_OP"},   {"?=", "EQ_MATCH"},
        {"?/=", "NE_MATCH"},   {"?<", "LT_MATCH"},  {"?<=", "LE_MATCH"},  {"?>", "GT_MATCH"},    {"?>=", "GE_MATCH"}};
    for(auto [spelling, symbol] : delimiters) {
        DYNAMIC_SECTION(spelling) {
            std::string source(spelling);
            antlr4::ANTLRInputStream input(source);
            vhdlLexer lexer(&input);
            collector errors;
            lexer.removeErrorListeners();
            lexer.addErrorListener(&errors);
            auto token = lexer.nextToken();
            CHECK(lexer.getVocabulary().getSymbolicName(token->getType()) == symbol);
            CHECK(token->getText() == source);
            CHECK(token->getStartIndex() == 0);
            CHECK(token->getStopIndex() == source.size() - 1);
            CHECK(lexer.nextToken()->getType() == antlr4::Token::EOF);
            CHECK(errors.errors.empty());
            if(source.size() > 1) {
                auto separated = joined(source, [](char ch) { return std::string(1, ch); });
                std::replace(separated.begin(), separated.end(), ',', ' ');
                antlr4::ANTLRInputStream split_input(separated);
                vhdlLexer split_lexer(&split_input);
                CHECK(split_lexer.nextToken()->getType() != token->getType());
            }
        }
    }
}

TEST_CASE("VHDL2008 AST retains choices, timing, assignment modes and matching flags", "[VHDL2008][P0][ast]") {
    auto load = [](parser::parser& parser, const std::string& id) {
        for(const auto& c : parser_2008_cases)
            if(c.id == id)
                return parser.parse_str(read_source(fixture_root() / c.source), parser::encoding::UTF_8, "work", c.source);
        throw std::runtime_error("Missing catalog ID: " + id);
    };
    SECTION("named and range aggregate choices") {
        parser::parser parser;
        auto df = load(parser, "E05-named");
        auto e = std::get<ast::simple_expression*>(rhs(process(df)->sequential_statements[0]));
        auto a = std::get<ast::aggregate*>(e->first_primary);
        REQUIRE(a);
        REQUIRE(a->elem_assoc.size() == 3);
        for(auto* item : a->elem_assoc) {
            REQUIRE(item);
            CHECK(item->choices.size() == 1);
        }
        auto last = std::get<ast::literal_node*>(a->elem_assoc.back()->choices[0]);
        REQUIRE(last);
        CHECK(last->text == "OTHERS");
        CHECK(ast::detail::to_string(a) == "(0 => a, 1 => b, OTHERS => c)");
        auto range_df = load(parser, "E05-range-choice");
        auto re = std::get<ast::simple_expression*>(rhs(process(range_df)->sequential_statements[0]));
        auto ra = std::get<ast::aggregate*>(re->first_primary);
        REQUIRE(ra);
        REQUIRE(ra->elem_assoc.size() == 2);
        auto range = std::get<ast::explicit_range*>(ra->elem_assoc[0]->choices[0]);
        REQUIRE(range);
        CHECK(range->direction == ast::direction_e::TO);
        CHECK(shape(range->left) == "0");
        CHECK(shape(range->right) == "2");
    }
    SECTION("waveform values and delay defaults") {
        for(const auto* name : {"simple", "delayed", "transport", "reject", "null", "unaffected"}) {
            DYNAMIC_SECTION(name) {
                parser::parser parser;
                auto df = load(parser, std::string("S02-") + name);
                auto w = std::get<ast::simple_waveform_assignment*>(process(df)->sequential_statements[0]->stmt);
                REQUIRE(w);
                CHECK(w->delay_mechanism_type ==
                      (std::string(name) == "transport" ? ast::delay_mechanism_e::TRANSPORT : ast::delay_mechanism_e::INERTIAL));
                auto expected_size = std::string(name) == "delayed" ? 2 : std::string(name) == "unaffected" ? 0 : 1;
                REQUIRE(w->waveform.size() == expected_size);
                CHECK(present(w->delay_mechanism_reject) == (std::string(name) == "reject"));
                if(std::string(name) == "delayed") {
                    CHECK(shape(w->waveform[0].value) == "a");
                    CHECK(shape(w->waveform[1].value) == "b");
                    CHECK(shape(w->waveform[0].after_expression) == "5 ns");
                    CHECK(shape(w->waveform[1].after_expression) == "10 ns");
                }
                if(std::string(name) == "null")
                    CHECK(shape(w->waveform[0].value) == "null");
            }
        }
    }
    SECTION("delayed null waveforms retain separate value and time expressions") {
        auto check_element = [](const ast::waveform_element& element) {
            REQUIRE(present(element.value));
            REQUIRE(present(element.after_expression));
            auto value = std::get<ast::simple_expression*>(element.value);
            REQUIRE(value);
            REQUIRE(value->kind == ast::simple_expression_kind_e::PRIMARY);
            auto literal = std::get<ast::literal_node*>(value->first_primary);
            REQUIRE(literal);
            CHECK(literal->text == "null");
            CHECK(shape(element.after_expression) == "5 ns");
        };
        DYNAMIC_SECTION("sequential") {
            parser::parser parser;
            auto df = load(parser, "S02-delayed-null");
            auto p = process(df);
            REQUIRE(p->sequential_statements.size() == 2);
            auto assignment = std::get<ast::simple_waveform_assignment*>(p->sequential_statements[0]->stmt);
            REQUIRE(assignment);
            REQUIRE(assignment->waveform.size() == 1);
            CHECK(assignment->delay_mechanism_type == ast::delay_mechanism_e::INERTIAL);
            check_element(assignment->waveform[0]);
        }
        DYNAMIC_SECTION("concurrent") {
            parser::parser parser;
            auto df = load(parser, "C02-delayed-null");
            auto a = architecture(df);
            REQUIRE(a->concurrent_statements.size() == 1);
            auto block = std::get<ast::block_statement*>(a->concurrent_statements[0]->statement);
            REQUIRE(block);
            REQUIRE(block->concurrent_statements.size() == 1);
            auto assignment = std::get<ast::concurrent_signal_assignment_any*>(block->concurrent_statements[0]->statement);
            REQUIRE(assignment);
            CHECK(assignment->kind == ast::concurrent_signal_assignment_kind_e::SIMPLE);
            CHECK(assignment->guarded);
            CHECK(assignment->delay_mechanism_type == ast::delay_mechanism_e::INERTIAL);
            REQUIRE(assignment->waveform.size() == 1);
            REQUIRE(assignment->waveform[0]);
            check_element(*assignment->waveform[0]);
        }
    }
    SECTION("force and release distinguish absent mode") {
        for(const auto* form : {"force", "release"})
            for(const auto* suffix : {"", "-in", "-out"}) {
                DYNAMIC_SECTION(form << suffix) {
                    parser::parser parser;
                    auto df = load(parser, std::string("S03-") + form + suffix);
                    auto stmt = process(df)->sequential_statements[0]->stmt;
                    const auto expected = std::string(suffix) == "-in"    ? ast::force_mode_e::IN
                                          : std::string(suffix) == "-out" ? ast::force_mode_e::OUT
                                                                          : ast::force_mode_e::DEFAULT;
                    if(std::string(form) == "force") {
                        auto node = std::get<ast::simple_force_assignment*>(stmt);
                        REQUIRE(node);
                        CHECK(node->force_mode == expected);
                        REQUIRE(node->waveform.size() == 1);
                        CHECK(shape(node->waveform[0].value) == "a");
                    } else
                        CHECK(std::get<ast::simple_release_assignment*>(stmt)->force_mode == expected);
                }
            }
    }
    SECTION("matching case and selected assignment flags") {
        parser::parser parser;
        for(const auto* id : {"S05-case", "S05-matching-case"}) {
            auto df = load(parser, id);
            auto s = std::get<ast::case_statement*>(process(df)->sequential_statements[0]->stmt);
            REQUIRE(s);
            CHECK(s->is_matching == (std::string(id) == "S05-matching-case"));
            REQUIRE_FALSE(s->alternatives.empty());
            CHECK_FALSE(s->alternatives[0].statements.empty());
        }
        for(const auto* id : {"S04-selected", "S04-matching"}) {
            auto df = load(parser, id);
            auto s = std::get<ast::selected_variable_assignment*>(process(df)->sequential_statements[0]->stmt);
            REQUIRE(s);
            CHECK(s->is_questionable == (std::string(id) == "S04-matching"));
            REQUIRE(s->selected_expressions.size() == 2);
            CHECK(s->selected_expressions.back()->choices.size() == 1);
        }
        for(const auto* id : {"C02-selected", "C02-matching"}) {
            auto df = load(parser, id);
            auto s = std::get<ast::concurrent_selected_signal_assignment*>(architecture(df)->concurrent_statements[0]->statement);
            REQUIRE(s);
            CHECK(s->is_questionable == (std::string(id) == "C02-matching"));
            CHECK(s->selected_waveforms.size() == 2);
        }
    }
    SECTION("concurrent assignment category and modifiers") {
        parser::parser parser;
        for(const auto* id : {"C02-simple", "C02-conditional", "C02-postponed-assignment", "C02-guarded"}) {
            auto df = load(parser, id);
            auto s = std::get<ast::concurrent_signal_assignment_any*>(architecture(df)->concurrent_statements[0]->statement);
            REQUIRE(s);
            CHECK(s->kind == (std::string(id) == "C02-conditional" ? ast::concurrent_signal_assignment_kind_e::CONDITIONAL
                                                                   : ast::concurrent_signal_assignment_kind_e::SIMPLE));
            CHECK(s->postponed == (std::string(id) == "C02-postponed-assignment"));
            CHECK(s->guarded == (std::string(id) == "C02-guarded"));
            CHECK(s->delay_mechanism_type == ast::delay_mechanism_e::INERTIAL);
        }
    }
    SECTION("named and open associations preserve their operands") {
        parser::parser parser;
        auto df = load(parser, "D12-associations");
        auto i = std::get<ast::component_instantiation_statement*>(architecture(df)->concurrent_statements[0]->statement);
        REQUIRE(i);
        CHECK(i->architecture_id == "rtl");
        REQUIRE(i->port_map.size() == 3);
        CHECK(i->port_map[1]->formal_name == "q");
        REQUIRE(i->port_map[1]->act_designator);
        CHECK(shape(i->port_map[1]->act_designator->expr) == "b");
        CHECK(i->port_map[2]->formal_name == "r");
        REQUIRE(i->port_map[2]->act_designator);
        CHECK(i->port_map[2]->act_designator->is_open);
    }
}

TEST_CASE("VHDL2008 preserved aggregates resolve record fields without hiding invalid fields", "[VHDL2008][P0][semantic]") {
    for(bool invalid : {false, true}) {
        DYNAMIC_SECTION((invalid ? "missing record field" : "declared record field")) {
            parser::parser parser;
            const std::string source = "entity e is end; architecture rtl of e is "
                                       "type point is record x : integer; end record; "
                                       "begin process variable p : point := (x => 1); variable z : integer; "
                                       "begin z := p." +
                                       std::string(invalid ? "missing" : "x") + "; wait; end process; end;";
            auto files = parser.create_std_packages();
            auto df = parser.parse_str(source, parser::encoding::UTF_8, "work", "record.vhd");
            REQUIRE(df);
            files.push_back(df);
            vhdl_fe::elaborator elab(parser);
            elab.add_design_files(files);
            elab.resolve_references();
            REQUIRE(elab.get_diagnostics().empty());
            auto diagnostics = vhdl_fe::validate_resolved_ast({df});
            if(invalid) {
                CHECK(std::any_of(diagnostics.begin(), diagnostics.end(),
                                  [](const auto& d) { return d.message == "unresolved name: missing"; }));
            } else {
                CHECK(diagnostics.empty());
                auto expression = std::get<ast::simple_expression*>(rhs(process(df)->sequential_statements[0]));
                auto name = std::get<ast::name_node*>(expression->first_primary);
                REQUIRE(name);
                REQUIRE(std::holds_alternative<ast::element_declaration*>(name->resolved_ref));
                CHECK(std::get<ast::element_declaration*>(name->resolved_ref)->identifier == "x");
            }
        }
    }
}
