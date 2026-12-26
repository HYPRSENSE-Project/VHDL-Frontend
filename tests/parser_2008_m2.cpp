// SPDX-License-Identifier: MIT
#include "parser_2008_m2.h"
#include "parser_2008_cases.h"
#include <ast_helper.h>
#include <catch2/catch_test_macros.hpp>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iterator>
#include <map>
#include <parser.h>
#include <set>
#include <sstream>
#include <type_traits>

namespace {
template <class R, class F> std::string join(const R& r, F f, const char* sep = ",") {
    std::string s;
    for(auto const& v : r) {
        if(!s.empty())
            s += sep;
        s += f(v);
    }
    return s;
}
std::string expression(ast::expression_item e) { return ast::detail::to_string(e); }
std::string subtype(ast::subtype_indication*);
std::string constraint(ast::constraint_item);
std::string resolution(ast::resolution_indication* n) {
    if(!n)
        return {};
    if(!n->name.empty())
        return n->name;
    return std::visit(
        [](auto* r) -> std::string {
            if(!r)
                return {};
            using T = std::decay_t<decltype(*r)>;
            if constexpr(std::is_same_v<T, ast::resolution_indication>)
                return "(" + resolution(r) + ")";
            else
                return "(" + join(r->elems, [](auto* e) { return e->identifier + ":" + resolution(e->resolution); }) + ")";
        },
        n->elem_resolution);
}
std::string range(ast::discrete_range_item r) {
    return std::visit(
        [](auto* v) -> std::string {
            using T = std::decay_t<decltype(*v)>;
            if constexpr(std::is_same_v<T, ast::subtype_indication>)
                return subtype(v);
            else if constexpr(std::is_same_v<T, ast::attribute_range>)
                return v ? v->name + "'" + v->attribute_designator : "";
            else
                return ast::detail::to_string(v);
        },
        r);
}
std::string constraint(ast::constraint_item c) {
    return std::visit(
        [](auto* v) -> std::string {
            if(!v)
                return {};
            using T = std::decay_t<decltype(*v)>;
            if constexpr(std::is_same_v<T, ast::array_constraint>)
                return "(" + (v->is_open ? "open" : join(v->index_constraint, [](auto& r) { return range(r); })) + ")" +
                       constraint(v->element_constraint);
            else if constexpr(std::is_same_v<T, ast::record_constraint>)
                return "(" + join(v->constraint, [](auto& e) { return e.identifier + constraint(e.indication->constr); }) + ")";
            else if constexpr(std::is_same_v<T, ast::explicit_range>)
                return " range(" + ast::detail::to_string(v) + ")";
            else
                return " range(" + v->name + "'" + v->attribute_designator + ")";
        },
        c);
}
std::string subtype(ast::subtype_indication* n) {
    if(!n)
        return {};
    auto r = resolution(n->resolution);
    return (r.empty() ? "" : r + " ") + ast::detail::to_string(n->type) + constraint(n->constr);
}
std::string interface(ast::interface_declaration_item);
std::string interfaces(const std::vector<ast::interface_declaration_item>& list) {
    return join(list, [](const auto& i) { return interface(i); });
}
std::string interface(ast::interface_declaration_item item) {
    return std::visit(
        [](auto* n) -> std::string {
            REQUIRE(n);
            using T = std::decay_t<decltype(*n)>;
            if constexpr(std::is_same_v<T, ast::interface_type_declaration>)
                return "type " + n->identifier;
            else if constexpr(std::is_same_v<T, ast::interface_subprogram_declaration>) {
                auto s = std::visit(
                    [](auto* f) -> std::string {
                        REQUIRE(f);
                        using F = std::decay_t<decltype(*f)>;
                        if constexpr(std::is_same_v<F, ast::interface_function_specification>)
                            return "function " + f->designator + "(" + interfaces(f->formal_parameter_list) + ")->" +
                                   ast::detail::to_string(f->return_type_mark);
                        else
                            return "procedure " + f->designator + "(" + interfaces(f->formal_parameter_list) + ")";
                    },
                    n->nterface_subprogram_specification);
                if(n->is_box)
                    s += "=<>";
                else if(n->interface_subprogram_default)
                    s += "=" + ast::detail::to_string(n->interface_subprogram_default);
                return s;
            } else if constexpr(std::is_same_v<T, ast::interface_package_declaration>) {
                auto map = n->map_type == ast::generic_map_aspect_e::BOX       ? "box"
                           : n->map_type == ast::generic_map_aspect_e::DEFAULT ? "default"
                                                                               : "map=" + std::to_string(n->generic_map_aspect.size());
                return "package " + n->identifier + "=" + ast::detail::to_string(n->name) + "(" + map + ")";
            } else {
                std::string kind;
                if constexpr(std::is_same_v<T, ast::interface_constant_declaration>)
                    kind = "constant";
                else if constexpr(std::is_same_v<T, ast::interface_variable_declaration>)
                    kind = "variable";
                else if constexpr(std::is_same_v<T, ast::interface_signal_declaration>)
                    kind = "signal";
                else
                    kind = "file";
                return kind + " " + n->identifier + ":" + subtype(n->subtype_indic);
            }
        },
        item);
}
std::string subprogram(ast::subprogram_declaration* n) {
    REQUIRE(n);
    std::string s = (n->is_function ? "function " : "procedure ") + n->designator + "[" + std::to_string(n->is_parameter) + "," +
                    std::to_string(n->is_pure) + "," + std::to_string(n->is_impure) + "]";
    if(!n->generic_list.empty())
        s += "<" + interfaces(n->generic_list) + ">";
    s += "(" + interfaces(n->parameter_list) + ")";
    if(n->is_function)
        s += "->" + ast::detail::to_string(n->return_type);
    if(!n->generic_map.empty())
        s += " map=" + std::to_string(n->generic_map.size());
    return s;
}
template <class T> std::string declaration(T*);
template <class R> std::string declarations(const R& v) {
    return join(v, [](const auto& i) { return std::visit([](auto* p) { return declaration(p); }, i); }, ";");
}
template <class T> std::string declaration(T* n) {
    REQUIRE(n);
    if constexpr(std::is_same_v<T, ast::type_declaration>) {
        if(n->is_incomplete)
            return "type " + n->identifier + "=incomplete";
        return "type " + n->identifier + "=" +
               std::visit(
                   [](auto* t) -> std::string {
                       REQUIRE(t);
                       using D = std::decay_t<decltype(*t)>;
                       if constexpr(std::is_same_v<D, ast::enumeration_type_definition>)
                           return "enum(" + join(t->enumeration_literals, [](auto* l) { return l->literal; }) + ")";
                       else if constexpr(std::is_same_v<D, ast::numeric_type_definition>) {
                           auto r = std::visit(
                               [](auto* v) -> std::string {
                                   REQUIRE(v);
                                   using V = std::decay_t<decltype(*v)>;
                                   if constexpr(std::is_same_v<V, ast::explicit_range>)
                                       return ast::detail::to_string(v);
                                   else
                                       return v->name + "'" + v->attribute_designator;
                               },
                               t->range);
                           if(!t->physical_unit)
                               return "range(" + r + ")";
                           auto p = t->physical_unit;
                           return "physical(" + r + ";" + p->primary_unit + ";" +
                                  join(p->secondary_unit_identifiers,
                                       [](auto* u) {
                                           return u->identifier + "=" + (u->magnitude.empty() ? "" : u->magnitude + " ") +
                                                  ast::detail::to_string(u->physical_literal_name);
                                       }) +
                                  ")";
                       } else if constexpr(std::is_same_v<D, ast::unbounded_array_definition>)
                           return "array(" + join(t->index_subtype_definitions, [](auto* i) { return ast::detail::to_string(i) + "<>"; }) +
                                  ";" + subtype(t->subtype_indication_) + ")";
                       else if constexpr(std::is_same_v<D, ast::constrained_array_definition>)
                           return "array(" + join(t->index_constraints, [](auto& i) { return range(i); }) + ";" +
                                  subtype(t->subtype_indication_) + ")";
                       else if constexpr(std::is_same_v<D, ast::record_type_definition>)
                           return "record(" +
                                  join(t->element_declarations,
                                       [](auto* e) { return e->identifier + ":" + subtype(e->element_subtype_definition); }) +
                                  ")";
                       else if constexpr(std::is_same_v<D, ast::subtype_indication>)
                           return "access(" + subtype(t) + ")";
                       else if constexpr(std::is_same_v<D, ast::type_mark>)
                           return "file(" + ast::detail::to_string(t) + ")";
                       else if constexpr(std::is_same_v<D, ast::protected_type_definition>)
                           return t->type == ast::protected_type_e::DECL ? "protected(" + declarations(t->declarations) + ")"
                                                                         : "protected_body(" + declarations(t->body_declarations) + ")";
                       else {
                           FAIL("Unmapped type alternative");
                           return {};
                       }
                   },
                   n->type);
    } else if constexpr(std::is_same_v<T, ast::subtype_declaration>)
        return "subtype " + n->identifier + "=" + subtype(n->indication);
    else if constexpr(std::is_same_v<T, ast::subprogram_declaration>)
        return subprogram(n);
    else if constexpr(std::is_same_v<T, ast::subprogram_body>)
        return "body(" + subprogram(n->specification) + ";" + std::to_string(n->declarative_items.size()) + ";" +
               std::to_string(n->sequential_statements.size()) + ")";
    else if constexpr(std::is_same_v<T, ast::subprogram_instantiation_declaration>)
        return std::string("instantiate ") + (n->is_function ? "function " : "procedure ") + n->designator + "=" +
               ast::detail::to_string(n->target_name) + ast::detail::to_string(n->signatue) +
               " map=" + std::to_string(n->generic_map.size());
    else if constexpr(std::is_same_v<T, ast::constant_declaration>)
        return "constant " + n->identifier + ":" + subtype(n->indication);
    else if constexpr(std::is_same_v<T, ast::variable_declaration>)
        return "variable " + n->identifier + ":" + subtype(n->indication);
    else if constexpr(std::is_same_v<T, ast::signal_declaration>)
        return "signal " + n->identifier + ":" + ast::detail::to_string(n->type) + constraint(n->constraint) +
               (n->is_bus        ? " bus"
                : n->is_register ? " register"
                                 : "") +
               "=" + expression(n->expression);
    else if constexpr(std::is_same_v<T, ast::file_declaration>)
        return "file " + n->identifier + ":" + subtype(n->indication) + " open " + expression(n->open_expression) + "=" +
               expression(n->file_logical_name);
    else if constexpr(std::is_same_v<T, ast::group_template_declaration>)
        return "group_template " + n->identifier + "(" +
               join(n->entity_class_entry_list,
                    [](auto* e) {
                        REQUIRE(e->entity_class == ast::entity_class_e::SIGNAL);
                        return std::string("signal") + (e->is_box ? "<>" : "");
                    }) +
               ")";
    else if constexpr(std::is_same_v<T, ast::group_declaration>)
        return "group " + n->identifier + ":" + n->name + "(" + join(n->group_constituent_list, [](auto& s) { return s; }) + ")";
    else if constexpr(std::is_same_v<T, ast::component_declaration>)
        return "component " + n->identifier + "<" + std::to_string(n->generic_list.size()) + ">(" + std::to_string(n->port_list.size()) +
               ")";
    else if constexpr(std::is_same_v<T, ast::disconnection_specification>)
        return "disconnect " + n->signal_name + ":" + ast::detail::to_string(n->type) + ":" + expression(n->after_expression);
    else {
        FAIL("Unmapped declaration snapshot");
        return {};
    }
}
template <class T> T* unit(ast::design_file* df) {
    for(auto& u : df->units)
        if(auto p = std::get_if<T*>(&u)) {
            REQUIRE(*p);
            return *p;
        }
    FAIL("Missing design unit");
    return nullptr;
}
} // namespace
std::string parser_2008_m2_observation(ast::design_file* df, const std::string& key) {
    if(key == "entity-statements") {
        auto e = unit<ast::entity_declaration>(df);
        return join(e->entity_statements, [](auto* s) {
            REQUIRE(s);
            return s->label + ":" +
                   std::visit(
                       [](auto* n) -> std::string {
                           REQUIRE(n);
                           using T = std::decay_t<decltype(*n)>;
                           if constexpr(std::is_same_v<T, ast::process_statement>)
                               return "process";
                           else if constexpr(std::is_same_v<T, ast::concurrent_assertion_statement>)
                               return "assert";
                           else
                               return "call";
                       },
                       s->statement);
        });
    }
    if(key == "configuration") {
        auto c = unit<ast::configuration_declaration>(df);
        REQUIRE(c->block_config);
        REQUIRE(c->block_config->block_spec);
        return c->identifier + ":" + c->name + ":" + c->block_config->block_spec->label + ":" +
               std::to_string(c->block_config->configuration_items.size());
    }
    if(key == "generics")
        return interfaces(unit<ast::entity_declaration>(df)->generic_list);
    if(key == "package") {
        auto p = unit<ast::package_declaration>(df);
        return p->identifier + "<" + interfaces(p->generic_list) + ">{" + declarations(p->declarations) + "}";
    }
    if(key == "package-instance") {
        auto p = unit<ast::package_instantiation_declaration>(df);
        return p->identifier + ":" + ast::detail::to_string(p->target_name) + ":" + std::to_string(p->generic_map.size());
    }
    auto a = unit<ast::architecture_body>(df);
    if(key == "declarations")
        return declarations(a->block_declarative_items);
    REQUIRE(a->concurrent_statements.size() == 1);
    auto statement = a->concurrent_statements[0]->statement;
    if(key == "external") {
        auto p = std::get<ast::process_statement*>(statement);
        REQUIRE(p);
        REQUIRE(p->sequential_statements.size() == 1);
        auto v = std::get<ast::simple_variable_assignment*>(p->sequential_statements[0]->stmt);
        REQUIRE(v);
        auto e = std::get<ast::simple_expression*>(v->value);
        REQUIRE(e);
        auto n = std::get<ast::name_node*>(e->first_primary);
        REQUIRE(n);
        REQUIRE(n->kind == ast::name_kind_e::EXTERNAL);
        REQUIRE(n->external);
        auto x = n->external;
        std::string kind = x->object_class == ast::entity_class_e::SIGNAL     ? "signal"
                           : x->object_class == ast::entity_class_e::VARIABLE ? "variable"
                                                                              : "constant";
        std::string path = x->path_kind == ast::external_path_kind_e::ABSOLUTE  ? "absolute"
                           : x->path_kind == ast::external_path_kind_e::PACKAGE ? "package"
                                                                                : "relative";
        return kind + ":" + path + ":" + std::string(x->upward_levels, '^') +
               join(
                   x->path,
                   [](auto& part) {
                       auto index = expression(part.index);
                       return part.identifier + (index.empty() ? "" : "(" + index + ")");
                   },
                   ".") +
               ":" + subtype(x->subtype);
    }
    if(key == "block") {
        auto b = std::get<ast::block_statement*>(statement);
        REQUIRE(b);
        return std::string(expression(b->condition).empty() ? "plain" : "guard") + ":" + std::to_string(b->generic_list.size()) + ":" +
               std::to_string(b->port_list.size()) + ":" + std::to_string(b->block_declarative_items.size()) + ":" +
               std::to_string(b->concurrent_statements.size());
    }
    auto body = [](auto& b) {
        return std::to_string(b.has_begin) + ":" + std::to_string(b.has_end) + ":" + std::to_string(b.concurrent_statements.size()) +
               (b.end_label.empty() ? "" : ":" + b.end_label);
    };
    if(key == "generate") {
        auto g = std::get<ast::if_generate_statement*>(statement);
        REQUIRE(g);
        auto s = join(g->clauses, [&](auto* c) { return c->label + ":" + body(c->body); }, ";");
        if(g->has_else)
            s += ";else:" + g->else_label + ":" + body(g->else_body);
        return s;
    }
    if(key == "for-generate") {
        auto g = std::get<ast::for_generate_statement*>(statement);
        REQUIRE(g);
        return body(g->body);
    }
    FAIL("Unknown M2 oracle: " + key);
    return {};
}

namespace {
struct coverage_errors : antlr4::BaseErrorListener {
    size_t count{0};
    void syntaxError(antlr4::Recognizer*, antlr4::Token*, size_t, size_t, const std::string&, std::exception_ptr) override { ++count; }
};
void record_alternatives(antlr4::tree::ParseTree* node, const std::vector<std::string>& names, const std::string& id,
                         const antlr4::dfa::Vocabulary& vocabulary, std::map<std::string, std::set<std::string>>& hits) {
    auto context = dynamic_cast<antlr4::ParserRuleContext*>(node);
    if(!context)
        return;
    auto alternative = context->getAltNumber();
    // ANTLR rewrites this left-recursive rule. Reconstruct its original outer
    // alternative using the typed children rather than the transformed ATN number.
    if(auto name = dynamic_cast<vhdl_antlr::vhdlParser::NameContext*>(context))
        alternative = name->name_literal() ? 1 : name->external_name() ? 3 : 2;
    const auto& rule = names.at(context->getRuleIndex());
    // ANTLR also folds sets of token-only alternatives into one ATN branch.
    // Normalize those using the independently inventoried source rule tokens.
    if(context->children.size() == 1) {
        if(auto token = dynamic_cast<antlr4::tree::TerminalNode*>(context->children[0])) {
            for(const auto& item : parser_2008_token_alternatives)
                if(rule == item.rule && token->getSymbol()->getType() == context->getStart()->getType()) {
                    if(vocabulary.getSymbolicName(token->getSymbol()->getType()) == item.token)
                        alternative = item.alternative;
                }
        }
    }
    REQUIRE(alternative > 0);
    hits[rule + "#" + std::to_string(alternative)].insert(id);
    for(auto* child : context->children)
        record_alternatives(child, names, id, vocabulary, hits);
}
} // namespace
TEST_CASE("2008 grammar alternative coverage driver", "[.][coverage-driver]") {
    using namespace vhdl_antlr;
    auto output = std::getenv("PARSER_2008_COVERAGE_OUTPUT");
    REQUIRE(output != nullptr);
    std::map<std::string, std::set<std::string>> hits;
    const auto root = std::filesystem::path(__FILE__).parent_path() / "inputs/parser_2008";
    for(const auto& c : parser_2008_cases) {
        if(std::string(c.grammar) != "accept")
            continue;
        INFO(c.id);
        std::ifstream file(root / c.source, std::ios::binary);
        REQUIRE(file.is_open());
        std::string source{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
        antlr4::ANTLRInputStream input(source);
        vhdlLexer lexer(&input);
        coverage_errors errors;
        lexer.removeErrorListeners();
        lexer.addErrorListener(&errors);
        antlr4::CommonTokenStream tokens(&lexer);
        vhdlParser parser(&tokens);
        parser.removeErrorListeners();
        parser.addErrorListener(&errors);
        auto tree = parser.design_file();
        REQUIRE(errors.count == 0);
        REQUIRE(tokens.LA(1) == antlr4::Token::EOF);
        record_alternatives(tree, parser.getRuleNames(), c.id, parser.getVocabulary(), hits);
    }
    std::ofstream report(output);
    REQUIRE(report.is_open());
    for(auto const& [alternative, ids] : hits)
        for(auto const& id : ids)
            report << alternative << '\t' << id << '\n';
    report.close();
    REQUIRE(report.good());
}

namespace {
ast::design_file* fixture(parser::parser& parser, const std::string& id) {
    for(auto const& c : parser_2008_cases)
        if(id == c.id) {
            std::ifstream file(std::filesystem::path(__FILE__).parent_path() / "inputs/parser_2008" / c.source, std::ios::binary);
            REQUIRE(file.is_open());
            std::string source{std::istreambuf_iterator<char>(file), std::istreambuf_iterator<char>()};
            return parser.parse_str(source, parser::encoding::UTF_8, "work", c.source);
        }
    FAIL("Missing fixture: " + id);
    return nullptr;
}
template <class T> T* block_declaration(ast::design_file* df, size_t index) {
    auto a = unit<ast::architecture_body>(df);
    REQUIRE(index < a->block_declarative_items.size());
    auto p = std::get<T*>(a->block_declarative_items[index]);
    REQUIRE(p);
    return p;
}
} // namespace
TEST_CASE("VHDL2008 M2 preserves language breadth in the AST", "[VHDL2008][P1][M2][ast]") {
    parser::parser parser;
    SECTION("configuration binding maps and nested architecture survive") {
        auto df = fixture(parser, "D03-entity-binding");
        auto c = unit<ast::configuration_declaration>(df);
        REQUIRE(c->block_config);
        REQUIRE(c->block_config->configuration_items.size() == 1);
        auto component = std::get<ast::component_configuration*>(c->block_config->configuration_items[0]);
        REQUIRE(component);
        REQUIRE(component->component_spec);
        CHECK(component->component_spec->instantiations == std::vector<std::string>{"u"});
        CHECK(component->component_spec->name == "child");
        REQUIRE(component->binding);
        CHECK(component->binding->type == ast::entity_aspect_e::ENTITY);
        CHECK(component->binding->unit_ref == "work.impl");
        CHECK(component->binding->identifier == "gates");
        REQUIRE(component->binding->generic_map.size() == 1);
        REQUIRE(component->binding->port_map.size() == 1);
        CHECK(component->binding->port_map[0]->formal_name == "a");
        REQUIRE(component->block_config);
        REQUIRE(component->block_config->block_spec);
        CHECK(component->block_config->block_spec->label == "gates");
    }
    SECTION("interface package maps and formal subprogram contract defaults") {
        auto df = fixture(parser, "D11-generic-kinds");
        auto e = unit<ast::entity_declaration>(df);
        REQUIRE(e->generic_list.size() == 5);
        REQUIRE(std::holds_alternative<ast::interface_constant_declaration*>(e->generic_list[1]));
        auto constant = std::get<ast::interface_constant_declaration*>(e->generic_list[1]);
        CHECK(expression(constant->expression) == "1");
        auto f = std::get<ast::interface_subprogram_declaration*>(e->generic_list[2]);
        REQUIRE(f);
        CHECK(f->is_box);
        CHECK(f->interface_subprogram_default == nullptr);
        auto fn = std::get<ast::interface_function_specification*>(f->nterface_subprogram_specification);
        REQUIRE(fn);
        CHECK(ast::detail::to_string(fn->return_type_mark) == "t");
        REQUIRE(fn->formal_parameter_list.size() == 1);
        CHECK(std::holds_alternative<ast::interface_constant_declaration*>(fn->formal_parameter_list[0]));
        auto package = std::get<ast::interface_package_declaration*>(e->generic_list[4]);
        REQUIRE(package);
        CHECK(package->map_type == ast::generic_map_aspect_e::BOX);
    }
    SECTION("generic instantiation keeps signature and actual operands") {
        auto df = fixture(parser, "D11-function-instantiation");
        auto f = block_declaration<ast::subprogram_instantiation_declaration>(df, 0);
        CHECK(f->is_function);
        REQUIRE(f->signatue);
        REQUIRE(f->signatue->type_marks.size() == 1);
        CHECK(ast::detail::to_string(f->signatue->return_type_mark) == "integer");
        REQUIRE(f->generic_map.size() == 1);
        CHECK(f->generic_map[0]->formal_name == "t");
        REQUIRE(f->generic_map[0]->act_designator);
        CHECK(expression(f->generic_map[0]->act_designator->expr) == "integer");
    }
    SECTION("composite element constraints have distinct recursive nodes") {
        auto df = fixture(parser, "D07-array-of-record-constraint");
        auto s = block_declaration<ast::subtype_declaration>(df, 2);
        REQUIRE(s->indication);
        auto a = std::get<ast::array_constraint*>(s->indication->constr);
        REQUIRE(a);
        REQUIRE(a->index_constraint.size() == 1);
        auto r = std::get<ast::record_constraint*>(a->element_constraint);
        REQUIRE(r);
        REQUIRE(r->constraint.size() == 1);
        CHECK(r->constraint[0].identifier == "d");
        REQUIRE(r->constraint[0].indication);
        auto inner = std::get<ast::array_constraint*>(r->constraint[0].indication->constr);
        REQUIRE(inner);
        auto bounds = std::get<ast::explicit_range*>(inner->index_constraint[0]);
        REQUIRE(bounds);
        CHECK(bounds->direction == ast::direction_e::DOWNTO);
        CHECK(expression(bounds->left) == "3");
        CHECK(expression(bounds->right) == "0");
    }
    SECTION("unbounded arrays keep their element subtype") {
        auto df = fixture(parser, "D07-nested-array-constraints");
        auto t = block_declaration<ast::type_declaration>(df, 0);
        auto a = std::get<ast::unbounded_array_definition*>(t->type);
        REQUIRE(a);
        REQUIRE(a->subtype_indication_);
        CHECK(ast::detail::to_string(a->subtype_indication_->type) == "bit_vector");
        auto s = block_declaration<ast::subtype_declaration>(df, 1);
        auto outer = std::get<ast::array_constraint*>(s->indication->constr);
        REQUIRE(outer);
        CHECK(std::get<ast::array_constraint*>(outer->element_constraint) != nullptr);
    }
    SECTION("protected private state and method bodies retain their contents") {
        auto df = fixture(parser, "D08-protected-body");
        auto t = block_declaration<ast::type_declaration>(df, 0);
        auto p = std::get<ast::protected_type_definition*>(t->type);
        REQUIRE(p);
        CHECK(p->type == ast::protected_type_e::BODY);
        REQUIRE(p->body_declarations.size() == 2);
        auto v = std::get<ast::variable_declaration*>(p->body_declarations[0]);
        REQUIRE(v);
        CHECK(expression(v->expr) == "false");
        auto b = std::get<ast::subprogram_body*>(p->body_declarations[1]);
        REQUIRE(b);
        REQUIRE(b->sequential_statements.size() == 1);
        CHECK(std::holds_alternative<ast::simple_variable_assignment*>(b->sequential_statements[0]->stmt));
    }
    SECTION("attribute arguments are separate from the designator") {
        auto df = fixture(parser, "B01-length");
        auto a = unit<ast::architecture_body>(df);
        auto p = std::get<ast::process_statement*>(a->concurrent_statements[0]->statement);
        REQUIRE(p);
        auto v = std::get<ast::simple_variable_assignment*>(p->sequential_statements[0]->stmt);
        REQUIRE(v);
        auto e = std::get<ast::simple_expression*>(v->value);
        REQUIRE(e);
        auto n = std::get<ast::name_node*>(e->first_primary);
        REQUIRE(n);
        REQUIRE(n->attribute);
        CHECK(n->kind == ast::name_kind_e::ATTRIBUTE);
        CHECK(n->attribute->designator == "length");
        CHECK(expression(n->attribute->argument) == "1");
        REQUIRE(n->prefix);
        CHECK(n->prefix->value == "a");
    }
    SECTION("attribute ranges preserve dimension expressions") {
        auto df = fixture(parser, "B01-range-constraint-argument");
        auto t = block_declaration<ast::subtype_declaration>(df, 0);
        REQUIRE(t->indication);
        auto r = std::get<ast::attribute_range*>(t->indication->constr);
        REQUIRE(r);
        CHECK(r->name == "a");
        CHECK(r->attribute_designator == "range");
        CHECK(expression(r->argument) == "2");
        CHECK(ast::detail::to_string(t->indication) == "integer range a'range(2)");
    }
    SECTION("generate declaration regions and all branch end labels survive") {
        auto df = fixture(parser, "C05-complete-bodies");
        auto a = unit<ast::architecture_body>(df);
        auto g = std::get<ast::if_generate_statement*>(a->concurrent_statements[0]->statement);
        REQUIRE(g);
        REQUIRE(g->clauses.size() == 2);
        REQUIRE(g->clauses[0]->body.block_declarative_items.size() == 1);
        CHECK(g->clauses[0]->body.end_label == "yes");
        CHECK(g->clauses[1]->body.end_label == "maybe");
        CHECK(g->else_label == "no");
        CHECK(g->else_body.end_label == "no");
        CHECK(g->clauses[0]->body.has_begin);
        CHECK(g->else_body.has_end);
        CHECK_FALSE(g->else_body.has_begin);
    }
}
