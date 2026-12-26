// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MINRES Technologies GmbH

#include <algorithm>
#include <array>
#include <ast_helper.h>
#include <ast_nodes.h>
#include <catch2/catch_test_macros.hpp>
#include <elaborator.h>
#include <filesystem>
#include <parser.h>
#include <validator.h>
#include <variant>

namespace {
const std::filesystem::path& test_directory() {
    static const auto path = std::filesystem::path(__FILE__).parent_path();
    return path;
}
} // namespace

TEST_CASE("input:elaboration/basic/001_minimal", "[single-file][single-instance]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    files.push_back(parser.parse_file("ieee/numeric_bit.vhdl", parser::encoding::UTF_8, "ieee"));
    files.push_back(parser.parse_file(test_directory() / "inputs/elaboration/basic/001_minimal.vhd", parser::encoding::UTF_8, "work"));
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top");
    REQUIRE(top_units[0]->port_list.size() == 2);
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* input_port = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[0]);
    REQUIRE(input_port != nullptr);
    REQUIRE(input_port->identifier == "a");
    REQUIRE(input_port->signal_mode == ast::signal_mode_e::IN);
    REQUIRE(input_port->subtype_indic != nullptr);
    REQUIRE(input_port->subtype_indic->type->name->value == "std_logic");

    auto const* output_port = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[1]);
    REQUIRE(output_port != nullptr);
    REQUIRE(output_port->identifier == "b");
    REQUIRE(output_port->signal_mode == ast::signal_mode_e::OUT);
    REQUIRE(output_port->subtype_indic != nullptr);
    REQUIRE(output_port->subtype_indic->type->name->value == "std_logic");

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top");
    REQUIRE(arch->block_declarative_items.empty());
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* concurrent_statement = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement != nullptr);
    REQUIRE(concurrent_statement->label.empty());

    auto const* assignment = std::get<ast::concurrent_signal_assignment_any*>(concurrent_statement->statement);
    REQUIRE(assignment != nullptr);
    REQUIRE(assignment->kind == ast::concurrent_signal_assignment_kind_e::SIMPLE);
    REQUIRE_FALSE(assignment->guarded);
    REQUIRE(assignment->waveform.size() == 1);

    auto const* target = std::get<ast::name_node*>(assignment->target);
    REQUIRE(target != nullptr);
    REQUIRE(target->value == "b");

    auto const* waveform = assignment->waveform[0];
    REQUIRE(waveform != nullptr);
    auto const* value = std::get<ast::simple_expression*>(waveform->value);
    REQUIRE(value != nullptr);
    REQUIRE(value->kind == ast::simple_expression_kind_e::PRIMARY);

    auto const* source = std::get<ast::name_node*>(value->first_primary);
    REQUIRE(source != nullptr);
    REQUIRE(source->value == "a");
}

TEST_CASE("input:elaboration/add4/add4", "[multi-file][hierarchy]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    files.push_back(parser.parse_file("ieee/numeric_bit.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 3>{"inputs/elaboration/add4/va.vhdl", "inputs/elaboration/add4/ha.vhdl",
                                            "inputs/elaboration/add4/add4.vhdl"}) {
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "add4");
    REQUIRE(top_units[0]->port_list.size() == 5);
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* input_a = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[0]);
    REQUIRE(input_a != nullptr);
    REQUIRE(input_a->identifier == "A");
    REQUIRE(input_a->signal_mode == ast::signal_mode_e::IN);
    REQUIRE(input_a->subtype_indic != nullptr);
    REQUIRE(input_a->subtype_indic->type->name->kind == ast::name_kind_e::SIMPLE);
    REQUIRE(ast::detail::to_string(input_a->subtype_indic) == "bit_vector(3 downto 0)");
    auto input_constraint = std::get<ast::array_constraint*>(input_a->subtype_indic->constr);
    REQUIRE(input_constraint != nullptr);
    REQUIRE(input_constraint->index_constraint.size() == 1);
    auto input_range = std::get<ast::explicit_range*>(input_constraint->index_constraint[0]);
    REQUIRE(input_range != nullptr);
    REQUIRE(input_range->direction == ast::direction_e::DOWNTO);
    REQUIRE(to_string(input_range->left) == "3");
    REQUIRE(to_string(input_range->right) == "0");
    REQUIRE_FALSE(std::holds_alternative<std::monostate>(input_a->subtype_indic->type->resolved_ref));

    auto const* input_b = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[1]);
    REQUIRE(input_b != nullptr);
    REQUIRE(input_b->identifier == "B");
    REQUIRE(input_b->signal_mode == ast::signal_mode_e::IN);
    REQUIRE(input_b->subtype_indic != nullptr);
    REQUIRE(input_b->subtype_indic->type->name->kind == ast::name_kind_e::SIMPLE);
    REQUIRE(ast::detail::to_string(input_b->subtype_indic) == "bit_vector(3 downto 0)");
    REQUIRE_FALSE(std::holds_alternative<std::monostate>(input_b->subtype_indic->type->resolved_ref));

    auto const* carry_in = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[2]);
    REQUIRE(carry_in != nullptr);
    REQUIRE(carry_in->identifier == "C_in");
    REQUIRE(carry_in->signal_mode == ast::signal_mode_e::IN);
    REQUIRE(carry_in->subtype_indic != nullptr);
    REQUIRE(carry_in->subtype_indic->type->name->value == "bit");
    REQUIRE_FALSE(std::holds_alternative<std::monostate>(carry_in->subtype_indic->type->resolved_ref));

    auto const* sum = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[3]);
    REQUIRE(sum != nullptr);
    REQUIRE(sum->identifier == "S");
    REQUIRE(sum->signal_mode == ast::signal_mode_e::OUT);
    REQUIRE(sum->subtype_indic != nullptr);
    REQUIRE(sum->subtype_indic->type->name->kind == ast::name_kind_e::SIMPLE);
    REQUIRE(ast::detail::to_string(sum->subtype_indic) == "bit_vector(3 downto 0)");
    REQUIRE(std::get<ast::type_declaration*>(sum->subtype_indic->type->resolved_ref));

    auto const* carry_out = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[4]);
    REQUIRE(carry_out != nullptr);
    REQUIRE(carry_out->identifier == "C");
    REQUIRE(carry_out->signal_mode == ast::signal_mode_e::OUT);
    REQUIRE(carry_out->subtype_indic != nullptr);
    REQUIRE(carry_out->subtype_indic->type->name->value == "bit");

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "STRUCTURE");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "add4");
    REQUIRE(arch->concurrent_statements.size() == 4);

    for(std::size_t i = 0; i < arch->concurrent_statements.size(); ++i) {
        auto const* stmt = arch->concurrent_statements[i];
        REQUIRE(stmt != nullptr);
        REQUIRE(stmt->label == "va" + std::to_string(i));

        auto const* inst = std::get<ast::component_instantiation_statement*>(stmt->statement);
        REQUIRE(inst != nullptr);
        REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
        REQUIRE(inst->unit_name == "full_adder");
        REQUIRE(inst->generic_map.empty());
        REQUIRE(inst->port_map.size() == 5);
        REQUIRE(inst->component_ref != nullptr);
        REQUIRE(inst->entity_ref != nullptr);
        REQUIRE(inst->entity_ref->identifier == "full_adder");
        REQUIRE(inst->architecture_ref != nullptr);
        REQUIRE(inst->architecture_ref->identifier == "STRUCTURE");
    }
}

TEST_CASE("validator_reports_unresolved_names", "[validation][single-file]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    files.push_back(parser.parse_file(test_directory() / "inputs/elaboration/invalid/001_unknown_signal.vhd", parser::encoding::UTF_8, "work"));
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files.back()});
    REQUIRE(validation_diags.size() > 0);
    REQUIRE(std::find_if(validation_diags.begin(), validation_diags.end(),
                         [](const auto& diag) { return diag.message == "unresolved name: x"; }) != validation_diags.end());
}

ast::name_node const* check_call(ast::expression_item expression, const char* name, const char* result_type, const char* parameter_type,
                                 std::size_t parameter_count) {
    auto const* value = std::get<ast::simple_expression*>(expression);
    REQUIRE(value != nullptr);
    REQUIRE(value->kind == ast::simple_expression_kind_e::PRIMARY);
    auto const* call = std::get<ast::name_node*>(value->first_primary);
    REQUIRE(call != nullptr);
    REQUIRE(std::holds_alternative<ast::subprogram_declaration*>(call->resolved_ref));
    auto const* function = std::get<ast::subprogram_declaration*>(call->resolved_ref);
    REQUIRE(function != nullptr);
    REQUIRE(function->is_function);
    REQUIRE(function->designator == name);
    REQUIRE(function->return_type != nullptr);
    REQUIRE(function->return_type->name != nullptr);
    REQUIRE(function->return_type->name->value == result_type);
    REQUIRE(function->parameter_list.size() == parameter_count);
    for(auto const& parameter : function->parameter_list) {
        auto const* constant = std::get<ast::interface_constant_declaration*>(parameter);
        REQUIRE(constant != nullptr);
        REQUIRE(constant->subtype_indic != nullptr);
        REQUIRE(constant->subtype_indic->type != nullptr);
        REQUIRE(constant->subtype_indic->type->name != nullptr);
        REQUIRE(constant->subtype_indic->type->name->value == parameter_type);
    }
    REQUIRE(call->arguments != nullptr);
    REQUIRE(call->arguments->associations.size() == parameter_count);
    return call;
};

TEST_CASE("input:overloading/overloading", "[single-file][overloading]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file(test_directory() / "inputs/overloading/overloading.vhd", parser::encoding::UTF_8, "work"));
    REQUIRE(files.back() != nullptr);

    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    if(!elab_diags.empty())
        for(auto& e : elab_diags)
            std::cout << "elaboration " << e.message << " at line " << e.line << "\n";
    REQUIRE(elab_diags.empty());
    auto validation_diags = vhdl_fe::validate_resolved_ast({files.back()});
    if(!validation_diags.empty())
        for(auto& e : validation_diags)
            std::cout << "validation " << e.message << " at line " << e.line << "\n";
    REQUIRE(validation_diags.empty());

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "overloading_tb");
    REQUIRE(top_units[0]->port_list.empty());
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "sim");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "overloading_tb");
    REQUIRE(arch->concurrent_statements.size() == 1);
    REQUIRE(arch->concurrent_statements[0] != nullptr);
    REQUIRE(arch->concurrent_statements[0]->label == "checks");
    auto const* process = std::get<ast::process_statement*>(arch->concurrent_statements[0]->statement);
    REQUIRE(process != nullptr);

    struct expected_call {
        const char* name;
        const char* type;
        std::size_t parameter_count;
    };
    std::array<expected_call, 13> const expected{{
        {"combine", "integer", 2},
        {"combine", "boolean", 2},
        {"combine", "bit_vector", 2},
        {"combine", "integer", 3},
        {"combine", "integer", 2},
        {"combine", "bit_vector", 2},
        {"decode", "integer", 1},
        {"decode", "boolean", 1},
        {"decode", "integer", 1},
        {"decode", "boolean", 1},
        {"combine", "integer", 2},
        {"combine", "boolean", 2},
        {"combine", "integer", 2},
    }};
    std::size_t call_index = 0;
    for(auto const* statement : process->sequential_statements) {
        REQUIRE(statement != nullptr);
        auto const* assignment = std::get_if<ast::simple_variable_assignment*>(&statement->stmt);
        if(!assignment)
            continue;
        REQUIRE(*assignment != nullptr);
        if(call_index == expected.size())
            break;
        auto const& target = expected[call_index];
        CAPTURE(call_index);
        auto const* call = check_call((*assignment)->value, target.name, target.type,
                                      std::string(target.name) == "decode" ? "bit" : target.type, target.parameter_count);
        if(call_index == 10 || call_index == 11) {
            auto const* argument = call->arguments->associations[0];
            REQUIRE(argument != nullptr);
            REQUIRE(argument->act_designator != nullptr);
            check_call(argument->act_designator->expr, "decode", target.type, "bit", 1);
        }
        ++call_index;
    }
    REQUIRE(call_index == expected.size());
}
