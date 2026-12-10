// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MINRES Technologies GmbH

#include <array>
#include <ast_helper.h>
#include <ast_nodes.h>
#include <catch2/catch_test_macros.hpp>
#include <elaborator.h>
#include <filesystem>
#include <parser.h>
#include <validator.h>
#include <variant>

auto const my_path = std::filesystem::path(__FILE__).parent_path();
auto const root_path = my_path.parent_path();

TEST_CASE("binding.direct_instantiation.implicit_architecture", "[multi-file][binding][directinstantiation]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 2>{"inputs/binding/common/lu_4bit_1a.vhd", "inputs/binding/directinst/top_directinst_1i1a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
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
    REQUIRE(top_units[0]->identifier == "top_directinst_1i1a");
    REQUIRE(top_units[0]->port_list.size() == 3);
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* input_port_a = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[0]);
    REQUIRE(input_port_a != nullptr);
    REQUIRE(input_port_a->identifier == "top_a_i");
    REQUIRE(input_port_a->signal_mode == ast::signal_mode_e::IN);
    REQUIRE(input_port_a->subtype_indic != nullptr);
    REQUIRE(input_port_a->subtype_indic->type->name->kind == ast::name_kind_e::SLICE);
    REQUIRE(to_string(input_port_a->subtype_indic->type->name) == "std_logic_vector(3 downto 0)");
    REQUIRE(std::get<ast::subtype_declaration*>(input_port_a->subtype_indic->type->resolved_ref));

    auto const* input_port_b = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[1]);
    REQUIRE(input_port_b != nullptr);
    REQUIRE(input_port_b->identifier == "top_b_i");
    REQUIRE(input_port_b->signal_mode == ast::signal_mode_e::IN);
    REQUIRE(input_port_b->subtype_indic != nullptr);
    REQUIRE(input_port_b->subtype_indic->type->name->kind == ast::name_kind_e::SLICE);
    REQUIRE(to_string(input_port_b->subtype_indic->type->name) == "std_logic_vector(3 downto 0)");
    REQUIRE(std::get<ast::subtype_declaration*>(input_port_b->subtype_indic->type->resolved_ref));

    auto const* output_port = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[2]);
    REQUIRE(output_port != nullptr);
    REQUIRE(output_port->identifier == "top_result_o");
    REQUIRE(output_port->signal_mode == ast::signal_mode_e::OUT);
    REQUIRE(output_port->subtype_indic != nullptr);
    REQUIRE(output_port->subtype_indic->type->name->kind == ast::name_kind_e::SLICE);
    REQUIRE(to_string(output_port->subtype_indic->type->name) == "std_logic_vector(3 downto 0)");
    REQUIRE(std::get<ast::subtype_declaration*>(output_port->subtype_indic->type->resolved_ref));

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_directinst_1i1a");
    REQUIRE(arch->block_declarative_items.empty());
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* concurrent_statements = arch->concurrent_statements[0];
    REQUIRE(concurrent_statements != nullptr);
    REQUIRE(concurrent_statements->label == "u_lu");

    auto const* inst = std::get<ast::component_instantiation_statement*>(concurrent_statements->statement);
    REQUIRE(inst != nullptr);
    REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::ENTITY);
    REQUIRE(inst->unit_name == "work.lu_4bit_1a");
    REQUIRE(inst->architecture_id.empty());
    REQUIRE(inst->generic_map.empty());
    REQUIRE(inst->port_map.size() == 3);
    REQUIRE(inst->component_ref == nullptr);
    REQUIRE(inst->configuration_ref == nullptr);
    REQUIRE(inst->entity_ref != nullptr);
    REQUIRE(inst->entity_ref->identifier == "lu_4bit_1a");
    REQUIRE(inst->entity_ref->architectures.size() == 1);
    REQUIRE(inst->entity_ref->port_list.size() == 3);
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[0]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[0])->identifier == "a_i");
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[1]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[1])->identifier == "b_i");
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[2]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[2])->identifier == "result_o");
    REQUIRE(inst->architecture_ref != nullptr);
    REQUIRE(inst->architecture_ref == inst->entity_ref->architectures[0]);
    REQUIRE(inst->architecture_ref->identifier == "and_arch");

    auto const* pmap0 = inst->port_map[0];
    REQUIRE(pmap0 != nullptr);
    REQUIRE(pmap0->formal_name == "a_i");
    REQUIRE(pmap0->actual_name.empty());
    auto const* formal_ref0 = std::get<ast::interface_signal_declaration*>(pmap0->formal_ref);
    REQUIRE(formal_ref0 != nullptr);
    REQUIRE(formal_ref0->identifier == "a_i");
    REQUIRE(formal_ref0 == std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[0]));
    REQUIRE(pmap0->act_designator != nullptr);
    auto const* actual_expr0 = std::get<ast::simple_expression*>(pmap0->act_designator->expr);
    REQUIRE(actual_expr0 != nullptr);
    REQUIRE(actual_expr0->kind == ast::simple_expression_kind_e::PRIMARY);
    auto const* actual_name0 = std::get<ast::name_node*>(actual_expr0->first_primary);
    REQUIRE(actual_name0 != nullptr);
    REQUIRE(actual_name0->value == "top_a_i");
    auto const* actual_ref0 = std::get<ast::interface_signal_declaration*>(actual_name0->resolved_ref);
    REQUIRE(actual_ref0 != nullptr);
    REQUIRE(actual_ref0 == input_port_a);

    auto const* pmap1 = inst->port_map[1];
    REQUIRE(pmap1 != nullptr);
    REQUIRE(pmap1->formal_name == "b_i");
    REQUIRE(pmap1->actual_name.empty());
    auto const* formal_ref1 = std::get<ast::interface_signal_declaration*>(pmap1->formal_ref);
    REQUIRE(formal_ref1 != nullptr);
    REQUIRE(formal_ref1->identifier == "b_i");
    REQUIRE(formal_ref1 == std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[1]));
    REQUIRE(pmap1->act_designator != nullptr);
    auto const* actual_expr1 = std::get<ast::simple_expression*>(pmap1->act_designator->expr);
    REQUIRE(actual_expr1 != nullptr);
    REQUIRE(actual_expr1->kind == ast::simple_expression_kind_e::PRIMARY);
    auto const* actual_name1 = std::get<ast::name_node*>(actual_expr1->first_primary);
    REQUIRE(actual_name1 != nullptr);
    REQUIRE(actual_name1->value == "top_b_i");
    auto const* actual_ref1 = std::get<ast::interface_signal_declaration*>(actual_name1->resolved_ref);
    REQUIRE(actual_ref1 != nullptr);
    REQUIRE(actual_ref1 == input_port_b);

    auto const* pmap2 = inst->port_map[2];
    REQUIRE(pmap2 != nullptr);
    REQUIRE(pmap2->formal_name == "result_o");
    REQUIRE(pmap2->actual_name.empty());
    auto const* formal_ref2 = std::get<ast::interface_signal_declaration*>(pmap2->formal_ref);
    REQUIRE(formal_ref2 != nullptr);
    REQUIRE(formal_ref2->identifier == "result_o");
    REQUIRE(formal_ref2 == std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[2]));
    REQUIRE(pmap2->act_designator != nullptr);
    auto const* actual_expr2 = std::get<ast::simple_expression*>(pmap2->act_designator->expr);
    REQUIRE(actual_expr2 != nullptr);
    REQUIRE(actual_expr2->kind == ast::simple_expression_kind_e::PRIMARY);
    auto const* actual_name2 = std::get<ast::name_node*>(actual_expr2->first_primary);
    REQUIRE(actual_name2 != nullptr);
    REQUIRE(actual_name2->value == "top_result_o");
    auto const* actual_ref2 = std::get<ast::interface_signal_declaration*>(actual_name2->resolved_ref);
    REQUIRE(actual_ref2 != nullptr);
    REQUIRE(actual_ref2 == output_port);
}

TEST_CASE("binding.direct_instantiation.explicit_architecture", "[multi-file][binding][directinstantiation]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 2>{"inputs/binding/common/lu_4bit_4a.vhd", "inputs/binding/directinst/top_directinst_1i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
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
    REQUIRE(top_units[0]->identifier == "top_directinst_1i4a");
    REQUIRE(top_units[0]->port_list.size() == 3);
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* input_port_a = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[0]);
    REQUIRE(input_port_a != nullptr);
    REQUIRE(input_port_a->identifier == "top_a_i");
    REQUIRE(input_port_a->signal_mode == ast::signal_mode_e::IN);
    REQUIRE(input_port_a->subtype_indic != nullptr);
    REQUIRE(input_port_a->subtype_indic->type->name->kind == ast::name_kind_e::SLICE);
    REQUIRE(to_string(input_port_a->subtype_indic->type->name) == "std_logic_vector(3 downto 0)");
    REQUIRE(std::get<ast::subtype_declaration*>(input_port_a->subtype_indic->type->resolved_ref));

    auto const* input_port_b = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[1]);
    REQUIRE(input_port_b != nullptr);
    REQUIRE(input_port_b->identifier == "top_b_i");
    REQUIRE(input_port_b->signal_mode == ast::signal_mode_e::IN);
    REQUIRE(input_port_b->subtype_indic != nullptr);
    REQUIRE(input_port_b->subtype_indic->type->name->kind == ast::name_kind_e::SLICE);
    REQUIRE(to_string(input_port_b->subtype_indic->type->name) == "std_logic_vector(3 downto 0)");
    REQUIRE(std::get<ast::subtype_declaration*>(input_port_b->subtype_indic->type->resolved_ref));

    auto const* output_port = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[2]);
    REQUIRE(output_port != nullptr);
    REQUIRE(output_port->identifier == "top_result_o");
    REQUIRE(output_port->signal_mode == ast::signal_mode_e::OUT);
    REQUIRE(output_port->subtype_indic != nullptr);
    REQUIRE(output_port->subtype_indic->type->name->kind == ast::name_kind_e::SLICE);
    REQUIRE(to_string(output_port->subtype_indic->type->name) == "std_logic_vector(3 downto 0)");
    REQUIRE(std::get<ast::subtype_declaration*>(output_port->subtype_indic->type->resolved_ref));

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_directinst_1i4a");
    REQUIRE(arch->block_declarative_items.empty());
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* concurrent_statement = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement != nullptr);
    REQUIRE(concurrent_statement->label == "u_lu");

    auto const* inst = std::get<ast::component_instantiation_statement*>(concurrent_statement->statement);
    REQUIRE(inst != nullptr);
    REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::ENTITY);
    REQUIRE(inst->unit_name == "work.lu_4bit_4a");
    REQUIRE(inst->architecture_id == "xor_arch");
    REQUIRE(inst->generic_map.empty());
    REQUIRE(inst->port_map.size() == 3);
    REQUIRE(inst->component_ref == nullptr);
    REQUIRE(inst->configuration_ref == nullptr);
    REQUIRE(inst->entity_ref != nullptr);
    REQUIRE(inst->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst->entity_ref->architectures.size() == 4);
    REQUIRE(inst->entity_ref->architectures[0]->identifier == "and_arch");
    REQUIRE(inst->entity_ref->architectures[1]->identifier == "or_arch");
    REQUIRE(inst->entity_ref->architectures[2]->identifier == "xor_arch");
    REQUIRE(inst->entity_ref->architectures[3]->identifier == "nor_arch");
    REQUIRE(inst->entity_ref->port_list.size() == 3);
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[0]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[0])->identifier == "a_i");
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[1]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[1])->identifier == "b_i");
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[2]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[2])->identifier == "result_o");
    REQUIRE(inst->architecture_ref != nullptr);
    REQUIRE(inst->architecture_ref == inst->entity_ref->architectures[2]);
    REQUIRE(inst->architecture_ref->identifier == "xor_arch");

    auto const* pmap0 = inst->port_map[0];
    REQUIRE(pmap0 != nullptr);
    REQUIRE(pmap0->formal_name == "a_i");
    REQUIRE(pmap0->actual_name.empty());
    auto const* formal_ref0 = std::get<ast::interface_signal_declaration*>(pmap0->formal_ref);
    REQUIRE(formal_ref0 != nullptr);
    REQUIRE(formal_ref0->identifier == "a_i");
    REQUIRE(formal_ref0 == std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[0]));
    REQUIRE(pmap0->act_designator != nullptr);
    auto const* actual_expr0 = std::get<ast::simple_expression*>(pmap0->act_designator->expr);
    REQUIRE(actual_expr0 != nullptr);
    REQUIRE(actual_expr0->kind == ast::simple_expression_kind_e::PRIMARY);
    auto const* actual_name0 = std::get<ast::name_node*>(actual_expr0->first_primary);
    REQUIRE(actual_name0 != nullptr);
    REQUIRE(actual_name0->value == "top_a_i");
    auto const* actual_ref0 = std::get<ast::interface_signal_declaration*>(actual_name0->resolved_ref);
    REQUIRE(actual_ref0 != nullptr);
    REQUIRE(actual_ref0 == input_port_a);

    auto const* pmap1 = inst->port_map[1];
    REQUIRE(pmap1 != nullptr);
    REQUIRE(pmap1->formal_name == "b_i");
    REQUIRE(pmap1->actual_name.empty());
    auto const* formal_ref1 = std::get<ast::interface_signal_declaration*>(pmap1->formal_ref);
    REQUIRE(formal_ref1 != nullptr);
    REQUIRE(formal_ref1->identifier == "b_i");
    REQUIRE(formal_ref1 == std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[1]));
    REQUIRE(pmap1->act_designator != nullptr);
    auto const* actual_expr1 = std::get<ast::simple_expression*>(pmap1->act_designator->expr);
    REQUIRE(actual_expr1 != nullptr);
    REQUIRE(actual_expr1->kind == ast::simple_expression_kind_e::PRIMARY);
    auto const* actual_name1 = std::get<ast::name_node*>(actual_expr1->first_primary);
    REQUIRE(actual_name1 != nullptr);
    REQUIRE(actual_name1->value == "top_b_i");
    auto const* actual_ref1 = std::get<ast::interface_signal_declaration*>(actual_name1->resolved_ref);
    REQUIRE(actual_ref1 != nullptr);
    REQUIRE(actual_ref1 == input_port_b);

    auto const* pmap2 = inst->port_map[2];
    REQUIRE(pmap2 != nullptr);
    REQUIRE(pmap2->formal_name == "result_o");
    REQUIRE(pmap2->actual_name.empty());
    auto const* formal_ref2 = std::get<ast::interface_signal_declaration*>(pmap2->formal_ref);
    REQUIRE(formal_ref2 != nullptr);
    REQUIRE(formal_ref2->identifier == "result_o");
    REQUIRE(formal_ref2 == std::get<ast::interface_signal_declaration*>(inst->entity_ref->port_list[2]));
    REQUIRE(pmap2->act_designator != nullptr);
    auto const* actual_expr2 = std::get<ast::simple_expression*>(pmap2->act_designator->expr);
    REQUIRE(actual_expr2 != nullptr);
    REQUIRE(actual_expr2->kind == ast::simple_expression_kind_e::PRIMARY);
    auto const* actual_name2 = std::get<ast::name_node*>(actual_expr2->first_primary);
    REQUIRE(actual_name2 != nullptr);
    REQUIRE(actual_name2->value == "top_result_o");
    auto const* actual_ref2 = std::get<ast::interface_signal_declaration*>(actual_name2->resolved_ref);
    REQUIRE(actual_ref2 != nullptr);
    REQUIRE(actual_ref2 == output_port);
}

TEST_CASE("binding.default.single_architecture", "[multi-file][binding][defaultbinding]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 2>{"inputs/binding/common/lu_4bit_1a.vhd", "inputs/binding/defbind/top_defbind_1i1a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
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
    REQUIRE(top_units[0]->identifier == "top_defbind_1i1a");
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_defbind_1i1a");
    REQUIRE(arch->block_declarative_items.size() == 1);
    REQUIRE(std::holds_alternative<ast::component_declaration*>(arch->block_declarative_items[0]));
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* comp_decl = std::get<ast::component_declaration*>(arch->block_declarative_items[0]);
    REQUIRE(comp_decl != nullptr);
    REQUIRE(comp_decl->identifier == "lu_4bit_1a");
    REQUIRE(comp_decl->generic_list.empty());
    REQUIRE(comp_decl->port_list.size() == 3);
    REQUIRE(std::get<ast::interface_signal_declaration*>(comp_decl->port_list[0]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(comp_decl->port_list[0])->identifier == "a_i");
    REQUIRE(std::get<ast::interface_signal_declaration*>(comp_decl->port_list[1]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(comp_decl->port_list[1])->identifier == "b_i");
    REQUIRE(std::get<ast::interface_signal_declaration*>(comp_decl->port_list[2]) != nullptr);
    REQUIRE(std::get<ast::interface_signal_declaration*>(comp_decl->port_list[2])->identifier == "result_o");

    auto const* concurrent_statement = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement != nullptr);
    REQUIRE(concurrent_statement->label == "u_lu");

    auto const* inst = std::get<ast::component_instantiation_statement*>(concurrent_statement->statement);
    REQUIRE(inst != nullptr);
    REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst->unit_name == "lu_4bit_1a");
    REQUIRE(inst->architecture_id.empty());
    REQUIRE(inst->generic_map.empty());
    REQUIRE(inst->port_map.size() == 3);
    REQUIRE(inst->component_ref != nullptr);
    REQUIRE(inst->component_ref == comp_decl);
    REQUIRE(inst->configuration_ref == nullptr);
    REQUIRE(inst->entity_ref != nullptr);
    REQUIRE(inst->entity_ref->identifier == "lu_4bit_1a");
    REQUIRE(inst->entity_ref->architectures.size() == 1);
    REQUIRE(inst->architecture_ref != nullptr);
    REQUIRE(inst->architecture_ref == inst->entity_ref->architectures[0]);
    REQUIRE(inst->architecture_ref->identifier == "and_arch");

    auto const* pmap0 = inst->port_map[0];
    REQUIRE(pmap0 != nullptr);
    REQUIRE(pmap0->formal_name == "a_i");
    auto const* formal_ref0 = std::get<ast::interface_signal_declaration*>(pmap0->formal_ref);
    REQUIRE(formal_ref0 == std::get<ast::interface_signal_declaration*>(comp_decl->port_list[0]));

    auto const* pmap1 = inst->port_map[1];
    REQUIRE(pmap1 != nullptr);
    REQUIRE(pmap1->formal_name == "b_i");
    auto const* formal_ref1 = std::get<ast::interface_signal_declaration*>(pmap1->formal_ref);
    REQUIRE(formal_ref1 == std::get<ast::interface_signal_declaration*>(comp_decl->port_list[1]));

    auto const* pmap2 = inst->port_map[2];
    REQUIRE(pmap2 != nullptr);
    REQUIRE(pmap2->formal_name == "result_o");
    auto const* formal_ref2 = std::get<ast::interface_signal_declaration*>(pmap2->formal_ref);
    REQUIRE(formal_ref2 == std::get<ast::interface_signal_declaration*>(comp_decl->port_list[2]));
}

TEST_CASE("binding.default.multiple_architectures", "[multi-file][binding][defaultbinding]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 2>{"inputs/binding/common/lu_4bit_4a.vhd", "inputs/binding/defbind/top_defbind_1i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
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
    REQUIRE(top_units[0]->identifier == "top_defbind_1i4a");
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_defbind_1i4a");
    REQUIRE(arch->block_declarative_items.size() == 1);
    REQUIRE(std::holds_alternative<ast::component_declaration*>(arch->block_declarative_items[0]));
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* comp_decl = std::get<ast::component_declaration*>(arch->block_declarative_items[0]);
    REQUIRE(comp_decl != nullptr);
    REQUIRE(comp_decl->identifier == "lu_4bit_4a");
    REQUIRE(comp_decl->generic_list.empty());
    REQUIRE(comp_decl->port_list.size() == 3);

    auto const* concurrent_statement = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement != nullptr);
    REQUIRE(concurrent_statement->label == "u_lu");

    auto const* inst = std::get<ast::component_instantiation_statement*>(concurrent_statement->statement);
    REQUIRE(inst != nullptr);
    REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst->unit_name == "lu_4bit_4a");
    REQUIRE(inst->architecture_id.empty());
    REQUIRE(inst->generic_map.empty());
    REQUIRE(inst->port_map.size() == 3);
    REQUIRE(inst->component_ref != nullptr);
    REQUIRE(inst->component_ref == comp_decl);
    REQUIRE(inst->configuration_ref == nullptr);
    REQUIRE(inst->entity_ref != nullptr);
    REQUIRE(inst->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst->entity_ref->architectures.size() == 4);
    REQUIRE(inst->entity_ref->architectures[0]->identifier == "and_arch");
    REQUIRE(inst->entity_ref->architectures[1]->identifier == "or_arch");
    REQUIRE(inst->entity_ref->architectures[2]->identifier == "xor_arch");
    REQUIRE(inst->entity_ref->architectures[3]->identifier == "nor_arch");
    REQUIRE(inst->entity_ref->port_list.size() == 3);
    REQUIRE(inst->architecture_ref != nullptr);
    REQUIRE(inst->architecture_ref == inst->entity_ref->architectures[3]);
    REQUIRE(inst->architecture_ref->identifier == "nor_arch");
}

TEST_CASE("binding.configuration.use_entity_single_architecture", "[multi-file][binding][configuration][useentity]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 3>{"inputs/binding/common/lu_4bit_1a.vhd",
                                            "inputs/binding/configuration/top_config_useentity_1i1a_conf.vhd",
                                            "inputs/binding/configuration/top_config_useentity_1i1a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_useentity_1i1a");
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_config_useentity_1i1a");
    REQUIRE(arch->block_declarative_items.size() == 1);
    REQUIRE(std::holds_alternative<ast::component_declaration*>(arch->block_declarative_items[0]));
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* comp_decl = std::get<ast::component_declaration*>(arch->block_declarative_items[0]);
    REQUIRE(comp_decl != nullptr);
    REQUIRE(comp_decl->identifier == "lu_4bit_1a");
    REQUIRE(comp_decl->generic_list.empty());
    REQUIRE(comp_decl->port_list.size() == 3);

    auto const* concurrent_statement = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement != nullptr);
    REQUIRE(concurrent_statement->label == "u_lu");

    auto const* inst = std::get<ast::component_instantiation_statement*>(concurrent_statement->statement);
    REQUIRE(inst != nullptr);
    REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst->unit_name == "lu_4bit_1a");
    REQUIRE(inst->architecture_id.empty());
    REQUIRE(inst->generic_map.empty());
    REQUIRE(inst->port_map.size() == 3);
    REQUIRE(inst->component_ref != nullptr);
    REQUIRE(inst->component_ref == comp_decl);
    REQUIRE(inst->configuration_ref == nullptr);
    REQUIRE(inst->entity_ref != nullptr);
    REQUIRE(inst->entity_ref->identifier == "lu_4bit_1a");
    REQUIRE(inst->entity_ref->architectures.size() == 1);
    REQUIRE(inst->architecture_ref != nullptr);
    REQUIRE(inst->architecture_ref == inst->entity_ref->architectures[0]);
    REQUIRE(inst->architecture_ref->identifier == "and_arch");
}

TEST_CASE("binding.configuration.use_entity_explicit_architecture", "[multi-file][binding][configuration][useentity]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 3>{"inputs/binding/common/lu_4bit_4a.vhd",
                                            "inputs/binding/configuration/top_config_useentity_1i4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_useentity_1i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_useentity_1i4a");
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_config_useentity_1i4a");
    REQUIRE(arch->block_declarative_items.size() == 1);
    REQUIRE(std::holds_alternative<ast::component_declaration*>(arch->block_declarative_items[0]));
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* comp_decl = std::get<ast::component_declaration*>(arch->block_declarative_items[0]);
    REQUIRE(comp_decl != nullptr);
    REQUIRE(comp_decl->identifier == "lu_4bit_4a");

    auto const* concurrent_statement = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement != nullptr);
    REQUIRE(concurrent_statement->label == "u_lu");

    auto const* inst = std::get<ast::component_instantiation_statement*>(concurrent_statement->statement);
    REQUIRE(inst != nullptr);
    REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst->unit_name == "lu_4bit_4a");
    REQUIRE(inst->architecture_id.empty());
    REQUIRE(inst->generic_map.empty());
    REQUIRE(inst->port_map.size() == 3);
    REQUIRE(inst->component_ref != nullptr);
    REQUIRE(inst->component_ref == comp_decl);
    REQUIRE(inst->configuration_ref == nullptr);
    REQUIRE(inst->entity_ref != nullptr);
    REQUIRE(inst->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst->entity_ref->architectures.size() == 4);
    REQUIRE(inst->architecture_ref != nullptr);
    REQUIRE(inst->architecture_ref == inst->entity_ref->architectures[2]);
    REQUIRE(inst->architecture_ref->identifier == "xor_arch");
}

TEST_CASE("binding.configuration.selector_all", "[multi-file][binding][configuration][useentity]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 3>{"inputs/binding/common/lu_4bit_4a.vhd",
                                            "inputs/binding/configuration/top_config_useentity_2i4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_useentity_2i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_useentity_2i4a");
    REQUIRE(top_units[0]->port_list.size() == 6);
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_config_useentity_2i4a");
    REQUIRE(arch->block_declarative_items.size() == 1);
    REQUIRE(std::holds_alternative<ast::component_declaration*>(arch->block_declarative_items[0]));
    REQUIRE(arch->concurrent_statements.size() == 2);

    auto const* comp_decl = std::get<ast::component_declaration*>(arch->block_declarative_items[0]);
    REQUIRE(comp_decl != nullptr);
    REQUIRE(comp_decl->identifier == "lu_4bit_4a");

    auto const* concurrent_statement0 = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement0 != nullptr);
    REQUIRE(concurrent_statement0->label == "u_lu0");

    auto const* inst0 = std::get<ast::component_instantiation_statement*>(concurrent_statement0->statement);
    REQUIRE(inst0 != nullptr);
    REQUIRE(inst0->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst0->unit_name == "lu_4bit_4a");
    REQUIRE(inst0->architecture_id.empty());
    REQUIRE(inst0->generic_map.empty());
    REQUIRE(inst0->port_map.size() == 3);
    REQUIRE(inst0->component_ref != nullptr);
    REQUIRE(inst0->component_ref == comp_decl);
    REQUIRE(inst0->configuration_ref == nullptr);
    REQUIRE(inst0->entity_ref != nullptr);
    REQUIRE(inst0->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst0->entity_ref->architectures.size() == 4);
    REQUIRE(inst0->architecture_ref != nullptr);
    REQUIRE(inst0->architecture_ref == inst0->entity_ref->architectures[1]);
    REQUIRE(inst0->architecture_ref->identifier == "or_arch");

    auto const* concurrent_statement1 = arch->concurrent_statements[1];
    REQUIRE(concurrent_statement1 != nullptr);
    REQUIRE(concurrent_statement1->label == "u_lu1");

    auto const* inst1 = std::get<ast::component_instantiation_statement*>(concurrent_statement1->statement);
    REQUIRE(inst1 != nullptr);
    REQUIRE(inst1->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst1->unit_name == "lu_4bit_4a");
    REQUIRE(inst1->architecture_id.empty());
    REQUIRE(inst1->generic_map.empty());
    REQUIRE(inst1->port_map.size() == 3);
    REQUIRE(inst1->component_ref != nullptr);
    REQUIRE(inst1->component_ref == comp_decl);
    REQUIRE(inst1->configuration_ref == nullptr);
    REQUIRE(inst1->entity_ref != nullptr);
    REQUIRE(inst1->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst1->entity_ref->architectures.size() == 4);
    REQUIRE(inst1->architecture_ref != nullptr);
    REQUIRE(inst1->architecture_ref == inst1->entity_ref->architectures[1]);
    REQUIRE(inst1->architecture_ref->identifier == "or_arch");

    REQUIRE(inst0 != inst1);
    REQUIRE(inst0->architecture_ref == inst1->architecture_ref);
}

TEST_CASE("binding.configuration.selector_others", "[multi-file][binding][configuration][useentity]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 3>{"inputs/binding/common/lu_4bit_4a.vhd",
                                            "inputs/binding/configuration/top_config_useentity_3i4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_useentity_3i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_useentity_3i4a");
    REQUIRE(top_units[0]->port_list.size() == 9);
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_config_useentity_3i4a");
    REQUIRE(arch->block_declarative_items.size() == 1);
    REQUIRE(std::holds_alternative<ast::component_declaration*>(arch->block_declarative_items[0]));
    REQUIRE(arch->concurrent_statements.size() == 3);

    auto const* comp_decl = std::get<ast::component_declaration*>(arch->block_declarative_items[0]);
    REQUIRE(comp_decl != nullptr);
    REQUIRE(comp_decl->identifier == "lu_4bit_4a");

    auto const* concurrent_statement0 = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement0 != nullptr);
    REQUIRE(concurrent_statement0->label == "u_lu0");

    auto const* inst0 = std::get<ast::component_instantiation_statement*>(concurrent_statement0->statement);
    REQUIRE(inst0 != nullptr);
    REQUIRE(inst0->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst0->unit_name == "lu_4bit_4a");
    REQUIRE(inst0->architecture_id.empty());
    REQUIRE(inst0->generic_map.empty());
    REQUIRE(inst0->port_map.size() == 3);
    REQUIRE(inst0->component_ref != nullptr);
    REQUIRE(inst0->component_ref == comp_decl);
    REQUIRE(inst0->configuration_ref == nullptr);
    REQUIRE(inst0->entity_ref != nullptr);
    REQUIRE(inst0->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst0->entity_ref->architectures.size() == 4);
    REQUIRE(inst0->architecture_ref != nullptr);
    REQUIRE(inst0->architecture_ref == inst0->entity_ref->architectures[1]);
    REQUIRE(inst0->architecture_ref->identifier == "or_arch");

    auto const* concurrent_statement1 = arch->concurrent_statements[1];
    REQUIRE(concurrent_statement1 != nullptr);
    REQUIRE(concurrent_statement1->label == "u_lu1");

    auto const* inst1 = std::get<ast::component_instantiation_statement*>(concurrent_statement1->statement);
    REQUIRE(inst1 != nullptr);
    REQUIRE(inst1->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst1->unit_name == "lu_4bit_4a");
    REQUIRE(inst1->architecture_id.empty());
    REQUIRE(inst1->generic_map.empty());
    REQUIRE(inst1->port_map.size() == 3);
    REQUIRE(inst1->component_ref != nullptr);
    REQUIRE(inst1->component_ref == comp_decl);
    REQUIRE(inst1->configuration_ref == nullptr);
    REQUIRE(inst1->entity_ref != nullptr);
    REQUIRE(inst1->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst1->entity_ref->architectures.size() == 4);
    REQUIRE(inst1->architecture_ref != nullptr);
    REQUIRE(inst1->architecture_ref == inst1->entity_ref->architectures[2]);
    REQUIRE(inst1->architecture_ref->identifier == "xor_arch");

    auto const* concurrent_statement2 = arch->concurrent_statements[2];
    REQUIRE(concurrent_statement2 != nullptr);
    REQUIRE(concurrent_statement2->label == "u_lu2");

    auto const* inst2 = std::get<ast::component_instantiation_statement*>(concurrent_statement2->statement);
    REQUIRE(inst2 != nullptr);
    REQUIRE(inst2->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst2->unit_name == "lu_4bit_4a");
    REQUIRE(inst2->architecture_id.empty());
    REQUIRE(inst2->generic_map.empty());
    REQUIRE(inst2->port_map.size() == 3);
    REQUIRE(inst2->component_ref != nullptr);
    REQUIRE(inst2->component_ref == comp_decl);
    REQUIRE(inst2->configuration_ref == nullptr);
    REQUIRE(inst2->entity_ref != nullptr);
    REQUIRE(inst2->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst2->entity_ref->architectures.size() == 4);
    REQUIRE(inst2->architecture_ref != nullptr);
    REQUIRE(inst2->architecture_ref == inst2->entity_ref->architectures[2]);
    REQUIRE(inst2->architecture_ref->identifier == "xor_arch");

    REQUIRE(inst0 != inst1);
    REQUIRE(inst0->architecture_ref != inst1->architecture_ref);
    REQUIRE(inst1 != inst2);
    REQUIRE(inst1->architecture_ref == inst2->architecture_ref);
}

TEST_CASE("binding.configuration.use_configuration", "[multi-file][binding][configuration][useconfiguration]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 4>{"inputs/binding/common/lu_4bit_4a.vhd", "inputs/binding/configuration/lu_4bit_4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_useconfig_1i4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_useconfig_1i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 3], files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_useconfig_1i4a");
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_config_useconfig_1i4a");
    REQUIRE(arch->block_declarative_items.size() == 1);
    REQUIRE(std::holds_alternative<ast::component_declaration*>(arch->block_declarative_items[0]));
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* comp_decl = std::get<ast::component_declaration*>(arch->block_declarative_items[0]);
    REQUIRE(comp_decl != nullptr);
    REQUIRE(comp_decl->identifier == "lu_4bit_4a");

    auto const* concurrent_statement = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement != nullptr);
    REQUIRE(concurrent_statement->label == "u_lu");

    auto const* inst = std::get<ast::component_instantiation_statement*>(concurrent_statement->statement);
    REQUIRE(inst != nullptr);
    REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(inst->unit_name == "lu_4bit_4a");
    REQUIRE(inst->architecture_id.empty());
    REQUIRE(inst->generic_map.empty());
    REQUIRE(inst->port_map.size() == 3);
    REQUIRE(inst->component_ref != nullptr);
    REQUIRE(inst->component_ref == comp_decl);
    REQUIRE(inst->configuration_ref != nullptr);
    REQUIRE(inst->configuration_ref->identifier == "lu_4bit_4a_conf");
    REQUIRE(inst->entity_ref != nullptr);
    REQUIRE(inst->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst->entity_ref == inst->configuration_ref->entity_ref);
    REQUIRE(inst->entity_ref->architectures.size() == 4);
    REQUIRE(inst->architecture_ref != nullptr);
    REQUIRE(inst->architecture_ref->identifier == "xor_arch");
    REQUIRE(inst->architecture_ref != inst->entity_ref->architectures.back());
}

TEST_CASE("binding.configuration.direct_simple", "[multi-file][binding][configuration][directconfiguration]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 3>{"inputs/binding/common/lu_4bit_4a.vhd", "inputs/binding/configuration/lu_4bit_4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_directconfig_1i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_directconfig_1i4a");
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* arch = top_units[0]->architectures[0];
    REQUIRE(arch != nullptr);
    REQUIRE(arch->identifier == "rtl");
    REQUIRE(arch->primary != nullptr);
    REQUIRE(arch->primary->value == "top_config_directconfig_1i4a");
    REQUIRE(arch->block_declarative_items.empty());
    REQUIRE(arch->concurrent_statements.size() == 1);

    auto const* concurrent_statement = arch->concurrent_statements[0];
    REQUIRE(concurrent_statement != nullptr);
    REQUIRE(concurrent_statement->label == "u_lu");

    auto const* inst = std::get<ast::component_instantiation_statement*>(concurrent_statement->statement);
    REQUIRE(inst != nullptr);
    REQUIRE(inst->unit_kind == ast::instantiated_unit_kind_e::CONFIGURATION);
    REQUIRE(inst->unit_name == "work.lu_4bit_4a_conf");
    REQUIRE(inst->architecture_id.empty());
    REQUIRE(inst->generic_map.empty());
    REQUIRE(inst->port_map.size() == 3);
    REQUIRE(inst->component_ref == nullptr);
    REQUIRE(inst->configuration_ref != nullptr);
    REQUIRE(inst->configuration_ref->identifier == "lu_4bit_4a_conf");
    REQUIRE(inst->entity_ref != nullptr);
    REQUIRE(inst->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(inst->entity_ref == inst->configuration_ref->entity_ref);
    REQUIRE(inst->entity_ref->architectures.size() == 4);
    REQUIRE(inst->architecture_ref != nullptr);
    REQUIRE(inst->architecture_ref->identifier == "xor_arch");
}

TEST_CASE("binding.configuration.direct_nested", "[multi-file][binding][configuration][directconfiguration][nested]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 4>{"inputs/binding/common/lu_4bit_4a.vhd", "inputs/binding/configuration/mid_config_1i4a.vhd",
                                            "inputs/binding/configuration/mid_config_1i4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_directconfig_nested_1i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_directconfig_nested_1i4a");

    auto const* top_arch = top_units[0]->architectures[0];
    REQUIRE(top_arch != nullptr);
    REQUIRE(top_arch->concurrent_statements.size() == 1);

    auto const* top_statement = top_arch->concurrent_statements[0];
    REQUIRE(top_statement != nullptr);
    REQUIRE(top_statement->label == "u_mid");

    auto const* mid_inst = std::get<ast::component_instantiation_statement*>(top_statement->statement);
    REQUIRE(mid_inst != nullptr);
    REQUIRE(mid_inst->unit_kind == ast::instantiated_unit_kind_e::CONFIGURATION);
    REQUIRE(mid_inst->configuration_ref != nullptr);
    REQUIRE(mid_inst->configuration_ref->identifier == "mid_config_1i4a_conf");
    REQUIRE(mid_inst->entity_ref != nullptr);
    REQUIRE(mid_inst->entity_ref->identifier == "mid_config_1i4a");
    REQUIRE(mid_inst->architecture_ref != nullptr);
    REQUIRE(mid_inst->architecture_ref->identifier == "rtl");

    auto const* mid_arch = mid_inst->architecture_ref;
    REQUIRE(mid_arch->concurrent_statements.size() == 1);

    auto const* mid_statement = mid_arch->concurrent_statements[0];
    REQUIRE(mid_statement != nullptr);
    REQUIRE(mid_statement->label == "u_lu");

    auto const* lu_inst = std::get<ast::component_instantiation_statement*>(mid_statement->statement);
    REQUIRE(lu_inst != nullptr);
    REQUIRE(lu_inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(lu_inst->entity_ref != nullptr);
    REQUIRE(lu_inst->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(lu_inst->entity_ref->architectures.size() == 4);
    REQUIRE(lu_inst->architecture_ref != nullptr);
    REQUIRE(lu_inst->architecture_ref->identifier == "xor_arch");
}

TEST_CASE("binding.configuration.use_configuration_nested", "[multi-file][binding][configuration][useconfiguration][nested]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 5>{"inputs/binding/common/lu_4bit_4a.vhd", "inputs/binding/configuration/mid_config_1i4a.vhd",
                                            "inputs/binding/configuration/mid_config_1i4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_useconfig_nested_1i4a_conf.vhd",
                                            "inputs/binding/configuration/top_config_useconfig_nested_1i4a.vhd"}) {
        files.push_back(parser.parse_file(my_path / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 3], files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_useconfig_nested_1i4a");

    auto const* top_arch = top_units[0]->architectures[0];
    REQUIRE(top_arch != nullptr);
    REQUIRE(top_arch->concurrent_statements.size() == 1);

    auto const* top_statement = top_arch->concurrent_statements[0];
    REQUIRE(top_statement != nullptr);
    REQUIRE(top_statement->label == "u_mid");

    auto const* mid_inst = std::get<ast::component_instantiation_statement*>(top_statement->statement);
    REQUIRE(mid_inst != nullptr);
    REQUIRE(mid_inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(mid_inst->configuration_ref != nullptr);
    REQUIRE(mid_inst->configuration_ref->identifier == "mid_config_1i4a_conf");
    REQUIRE(mid_inst->entity_ref != nullptr);
    REQUIRE(mid_inst->entity_ref->identifier == "mid_config_1i4a");
    REQUIRE(mid_inst->architecture_ref != nullptr);
    REQUIRE(mid_inst->architecture_ref->identifier == "rtl");

    auto const* mid_arch = mid_inst->architecture_ref;
    REQUIRE(mid_arch->concurrent_statements.size() == 1);

    auto const* mid_statement = mid_arch->concurrent_statements[0];
    REQUIRE(mid_statement != nullptr);
    REQUIRE(mid_statement->label == "u_lu");

    auto const* lu_inst = std::get<ast::component_instantiation_statement*>(mid_statement->statement);
    REQUIRE(lu_inst != nullptr);
    REQUIRE(lu_inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(lu_inst->entity_ref != nullptr);
    REQUIRE(lu_inst->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(lu_inst->entity_ref->architectures.size() == 4);
    REQUIRE(lu_inst->architecture_ref != nullptr);
    REQUIRE(lu_inst->architecture_ref->identifier == "xor_arch");
}