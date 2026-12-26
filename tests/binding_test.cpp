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

namespace {
const std::filesystem::path& test_directory() {
    static const auto path = std::filesystem::path(__FILE__).parent_path();
    return path;
}
} // namespace

namespace {
void require_std_logic_vector(const ast::subtype_indication* subtype, std::string const& left, std::string const& right) {
    REQUIRE(subtype != nullptr);
    REQUIRE(subtype->type != nullptr);
    REQUIRE(subtype->type->name != nullptr);
    REQUIRE(subtype->type->name->kind == ast::name_kind_e::SIMPLE);
    REQUIRE(to_string(subtype->type->name) == "std_logic_vector");
    REQUIRE(std::get<ast::subtype_declaration*>(subtype->type->resolved_ref));

    auto const* constraint = std::get<ast::array_constraint*>(subtype->constr);
    REQUIRE(constraint != nullptr);
    REQUIRE_FALSE(constraint->is_open);
    REQUIRE(constraint->index_constraint.size() == 1);
    auto const* bounds = std::get<ast::explicit_range*>(constraint->index_constraint[0]);
    REQUIRE(bounds != nullptr);
    REQUIRE(bounds->direction == ast::direction_e::DOWNTO);
    REQUIRE(ast::detail::to_string(bounds->left) == left);
    REQUIRE(ast::detail::to_string(bounds->right) == right);
}
} // namespace

TEST_CASE("binding.direct_instantiation.implicit_architecture", "[multi-file][binding][directinstantiation]") {
    parser::parser parser;
    std::vector<ast::design_file*> files = parser.create_std_packages();
    files.push_back(parser.parse_file("ieee/std_logic_1164.vhdl", parser::encoding::UTF_8, "ieee"));
    for(auto i : std::array<std::string, 2>{"inputs/binding/common/lu_4bit_1a.vhd", "inputs/binding/directinst/top_directinst_1i1a.vhd"}) {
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
    REQUIRE(top_units[0]->identifier == "top_directinst_1i1a");
    REQUIRE(top_units[0]->port_list.size() == 3);
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* input_port_a = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[0]);
    REQUIRE(input_port_a != nullptr);
    REQUIRE(input_port_a->identifier == "top_a_i");
    REQUIRE(input_port_a->signal_mode == ast::signal_mode_e::IN);
    require_std_logic_vector(input_port_a->subtype_indic, "3", "0");

    auto const* input_port_b = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[1]);
    REQUIRE(input_port_b != nullptr);
    REQUIRE(input_port_b->identifier == "top_b_i");
    REQUIRE(input_port_b->signal_mode == ast::signal_mode_e::IN);
    require_std_logic_vector(input_port_b->subtype_indic, "3", "0");

    auto const* output_port = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[2]);
    REQUIRE(output_port != nullptr);
    REQUIRE(output_port->identifier == "top_result_o");
    REQUIRE(output_port->signal_mode == ast::signal_mode_e::OUT);
    require_std_logic_vector(output_port->subtype_indic, "3", "0");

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
    REQUIRE(top_units[0]->identifier == "top_directinst_1i4a");
    REQUIRE(top_units[0]->port_list.size() == 3);
    REQUIRE(top_units[0]->architectures.size() == 1);

    auto const* input_port_a = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[0]);
    REQUIRE(input_port_a != nullptr);
    REQUIRE(input_port_a->identifier == "top_a_i");
    REQUIRE(input_port_a->signal_mode == ast::signal_mode_e::IN);
    require_std_logic_vector(input_port_a->subtype_indic, "3", "0");

    auto const* input_port_b = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[1]);
    REQUIRE(input_port_b != nullptr);
    REQUIRE(input_port_b->identifier == "top_b_i");
    REQUIRE(input_port_b->signal_mode == ast::signal_mode_e::IN);
    require_std_logic_vector(input_port_b->subtype_indic, "3", "0");

    auto const* output_port = std::get<ast::interface_signal_declaration*>(top_units[0]->port_list[2]);
    REQUIRE(output_port != nullptr);
    REQUIRE(output_port->identifier == "top_result_o");
    REQUIRE(output_port->signal_mode == ast::signal_mode_e::OUT);
    require_std_logic_vector(output_port->subtype_indic, "3", "0");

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
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references("top_config_useentity_1i1a_conf");
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto const& hierarchy = elab.get_elaborated_top_modules();
    REQUIRE(hierarchy.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(hierarchy).empty());
    REQUIRE(hierarchy[0].children.size() == 1);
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

    auto const* inst = &hierarchy[0].children[0].binding;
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
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references("top_config_useentity_1i4a_conf");
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto const& hierarchy = elab.get_elaborated_top_modules();
    REQUIRE(hierarchy.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(hierarchy).empty());
    REQUIRE(hierarchy[0].children.size() == 1);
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

    auto const* inst = &hierarchy[0].children[0].binding;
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
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references("top_config_useentity_2i4a_conf");
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto const& hierarchy = elab.get_elaborated_top_modules();
    REQUIRE(hierarchy.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(hierarchy).empty());
    REQUIRE(hierarchy[0].children.size() == 2);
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

    auto const* inst0 = &hierarchy[0].children[0].binding;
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

    auto const* inst1 = &hierarchy[0].children[1].binding;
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
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references("top_config_useentity_3i4a_conf");
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto const& hierarchy = elab.get_elaborated_top_modules();
    REQUIRE(hierarchy.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(hierarchy).empty());
    REQUIRE(hierarchy[0].children.size() == 3);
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

    auto const* inst0 = &hierarchy[0].children[0].binding;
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

    auto const* inst1 = &hierarchy[0].children[1].binding;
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

    auto const* inst2 = &hierarchy[0].children[2].binding;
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
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references("top_config_useconfig_1i4a_conf");
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 3], files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto const& hierarchy = elab.get_elaborated_top_modules();
    REQUIRE(hierarchy.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(hierarchy).empty());
    REQUIRE(hierarchy[0].children.size() == 1);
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

    auto const* inst = &hierarchy[0].children[0].binding;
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
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto const& hierarchy = elab.get_elaborated_top_modules();
    REQUIRE(hierarchy.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(hierarchy).empty());
    REQUIRE(hierarchy[0].children.size() == 1);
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

    auto const* inst = &hierarchy[0].children[0].binding;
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
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references();
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto const& hierarchy = elab.get_elaborated_top_modules();
    REQUIRE(hierarchy.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(hierarchy).empty());
    REQUIRE(hierarchy[0].children.size() == 1);
    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_directconfig_nested_1i4a");

    auto const* top_arch = top_units[0]->architectures[0];
    REQUIRE(top_arch != nullptr);
    REQUIRE(top_arch->concurrent_statements.size() == 1);

    auto const* top_statement = top_arch->concurrent_statements[0];
    REQUIRE(top_statement != nullptr);
    REQUIRE(top_statement->label == "u_mid");

    auto const* mid_inst = &hierarchy[0].children[0].binding;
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

    REQUIRE(hierarchy[0].children[0].children.size() == 1);
    auto const* lu_inst = &hierarchy[0].children[0].children[0].binding;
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
        files.push_back(parser.parse_file(test_directory() / i, parser::encoding::UTF_8, "work"));
    }
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files({files});
    elab.resolve_references("top_config_useconfig_nested_1i4a_conf");
    auto elab_diags = elab.get_diagnostics();
    REQUIRE(elab_diags.size() == 0);
    auto validation_diags = vhdl_fe::validate_resolved_ast({files[files.size() - 3], files[files.size() - 2], files.back()});
    REQUIRE(validation_diags.size() == 0);

    auto const& hierarchy = elab.get_elaborated_top_modules();
    REQUIRE(hierarchy.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(hierarchy).empty());
    REQUIRE(hierarchy[0].children.size() == 1);
    auto top_units = elab.get_top_modules();
    REQUIRE(top_units.size() == 1);
    REQUIRE(top_units[0]->identifier == "top_config_useconfig_nested_1i4a");

    auto const* top_arch = top_units[0]->architectures[0];
    REQUIRE(top_arch != nullptr);
    REQUIRE(top_arch->concurrent_statements.size() == 1);

    auto const* top_statement = top_arch->concurrent_statements[0];
    REQUIRE(top_statement != nullptr);
    REQUIRE(top_statement->label == "u_mid");

    auto const* mid_inst = &hierarchy[0].children[0].binding;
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

    REQUIRE(hierarchy[0].children[0].children.size() == 1);
    auto const* lu_inst = &hierarchy[0].children[0].children[0].binding;
    REQUIRE(lu_inst != nullptr);
    REQUIRE(lu_inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT);
    REQUIRE(lu_inst->entity_ref != nullptr);
    REQUIRE(lu_inst->entity_ref->identifier == "lu_4bit_4a");
    REQUIRE(lu_inst->entity_ref->architectures.size() == 4);
    REQUIRE(lu_inst->architecture_ref != nullptr);
    REQUIRE(lu_inst->architecture_ref->identifier == "xor_arch");
}

TEST_CASE("binding.configuration.scope", "[binding][configuration][scope]") {
    parser::parser parser;
    auto files = parser.create_std_packages();
    // Register the configuration first to exercise independence from input order.
    std::string block_name = "selected";
    std::string nested_name = "b";
    std::string component_name = "leaf";
    bool inner_has_component = true;
    SECTION("selected architecture, nested block, generate, and bound architecture") {}
    SECTION("unknown architecture is diagnosed") { block_name = "missing_arch"; }
    SECTION("unknown block is diagnosed") { nested_name = "missing_block"; }
    SECTION("missing component remains unresolved") { component_name = "missing_component"; }
    SECTION("bound architecture does not inherit enclosing component declarations") { inner_has_component = false; }
    auto* config_file = parser.parse_str("configuration scoped of top is for " + block_name + R"(
            for all : leaf use entity work.leaf(gates); end for;
            for )" + nested_name + R"(
                for all : )" + component_name +
                                             R"( use entity work.leaf(gates); end for;
            end for;
            for g(0)
                for all : leaf use entity work.leaf(gates); end for;
            end for;
            for u_mid : middle
                use entity work.middle(inner);
                for inner
                    for all : leaf use entity work.leaf(gates); end for;
                end for;
            end for;
        end for; end configuration;)",
                                         parser::encoding::UTF_8, "work");
    files.push_back(config_file);
    auto* design = parser.parse_str(std::string(R"(
        entity leaf is end entity;
        architecture gates of leaf is begin end architecture;
        entity middle is end entity;
        architecture inner of middle is
        )") + (inner_has_component ? "component leaf is end component;" : "") +
                                        R"(
        begin
        end architecture;
        entity top is end entity;
        architecture selected of top is
            component leaf is end component;
            component middle is end component;
        begin
            u_leaf : leaf;
            u_mid : middle;
            b : block
                component leaf is end component;
            begin
                u_leaf : leaf;
            end block;
            g : for i in 0 to 1 generate
                component leaf is end component;
            begin
                u_leaf : leaf;
            end generate;
        end architecture;
        architecture other of top is
            component leaf is end component;
        begin
            u_leaf : leaf;
        end architecture;
    )",
                                    parser::encoding::UTF_8, "work");
    files.push_back(design);
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references();
    auto const& diagnostics = elab.get_diagnostics();
    if(block_name == "missing_arch" || nested_name == "missing_block") {
        REQUIRE(diagnostics.size() == 1);
        CHECK(diagnostics[0].message.find(block_name == "missing_arch" ? block_name : nested_name) != std::string::npos);
        return;
    }
    REQUIRE(diagnostics.empty());
    auto validation = vhdl_fe::validate_resolved_ast({config_file});
    if(component_name == "missing_component" || !inner_has_component) {
        REQUIRE(validation.size() == 1);
        CHECK(validation[0].message == "unresolved component specification: " + (inner_has_component ? component_name : "leaf"));
        return;
    }
    REQUIRE(validation.empty());

    auto* config = std::get<ast::configuration_declaration*>(config_file->units.back());
    REQUIRE(config != nullptr);
    auto* outer_config = config->block_config;
    REQUIRE(outer_config != nullptr);
    REQUIRE(outer_config->configuration_items.size() == 4);
    ast::architecture_body* selected = nullptr;
    ast::architecture_body* inner = nullptr;
    for(auto const& unit : design->units) {
        if(auto arch = std::get_if<ast::architecture_body*>(&unit)) {
            if((*arch)->identifier == "selected")
                selected = *arch;
            if((*arch)->identifier == "inner")
                inner = *arch;
        }
    }
    REQUIRE(selected != nullptr);
    REQUIRE(inner != nullptr);
    auto* outer_component = std::get<ast::component_configuration*>(outer_config->configuration_items[0]);
    CHECK(outer_component->component_spec->component_ref == std::get<ast::component_declaration*>(selected->block_declarative_items[0]));
    auto* block = std::get<ast::block_statement*>(selected->concurrent_statements[2]->statement);
    auto* block_config = std::get<ast::block_configuration*>(outer_config->configuration_items[1]);
    auto* block_component = std::get<ast::component_configuration*>(block_config->configuration_items[0]);
    CHECK(block_component->component_spec->component_ref == std::get<ast::component_declaration*>(block->block_declarative_items[0]));
    auto* generate = std::get<ast::for_generate_statement*>(selected->concurrent_statements[3]->statement);
    auto* generate_config = std::get<ast::block_configuration*>(outer_config->configuration_items[2]);
    auto* generate_component = std::get<ast::component_configuration*>(generate_config->configuration_items[0]);
    CHECK(generate_component->component_spec->component_ref ==
          std::get<ast::component_declaration*>(generate->body.block_declarative_items[0]));
    auto* middle_config = std::get<ast::component_configuration*>(outer_config->configuration_items[3]);
    REQUIRE(middle_config->block_config != nullptr);
    auto* inner_component = std::get<ast::component_configuration*>(middle_config->block_config->configuration_items[0]);
    CHECK(inner_component->component_spec->component_ref == std::get<ast::component_declaration*>(inner->block_declarative_items[0]));
}

TEST_CASE("binding.configuration.interface_scope", "[binding][configuration][scope]") {
    parser::parser parser;
    auto files = parser.create_std_packages();
    auto* design = parser.parse_str(R"(
        entity impl is
            generic (width : integer := 1);
            port (a : in bit);
        end entity;
        architecture rtl of impl is begin end architecture;
        entity top is end entity;
        architecture rtl of top is
            constant n : integer := 42;
            signal p : bit;
            component socket is
                generic (n : integer := 1);
                port (p : in bit);
            end component;
        begin
        end architecture;
        configuration scoped of top is
            for rtl
                for all : socket
                    use entity work.impl(rtl)
                        generic map (width => n)
                        port map (a => p);
                end for;
            end for;
        end configuration;
    )",
                                    parser::encoding::UTF_8, "work");
    files.push_back(design);
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references();
    REQUIRE(elab.get_diagnostics().empty());
    auto validation = vhdl_fe::validate_resolved_ast({design});
    for(auto const& diagnostic : validation)
        UNSCOPED_INFO(diagnostic.message);
    REQUIRE(validation.empty());
    auto* config = std::get<ast::configuration_declaration*>(design->units.back());
    auto* component = std::get<ast::component_configuration*>(config->block_config->configuration_items[0]);
    auto* declaration = component->component_spec->component_ref;
    REQUIRE(declaration != nullptr);
    auto* generic = component->binding->generic_map[0];
    auto* port = component->binding->port_map[0];
    auto* generic_expr = std::get<ast::simple_expression*>(generic->act_designator->expr);
    auto* port_expr = std::get<ast::simple_expression*>(port->act_designator->expr);
    CHECK(std::get<ast::name_node*>(generic_expr->first_primary)->resolved_ref ==
          std::visit([](auto* ref) -> ast::declaration_ref { return ref; }, declaration->generic_list[0]));
    CHECK(std::get<ast::name_node*>(port_expr->first_primary)->resolved_ref ==
          std::visit([](auto* ref) -> ast::declaration_ref { return ref; }, declaration->port_list[0]));
}

TEST_CASE("binding.configuration.instance_isolation", "[binding][configuration][hierarchy]") {
    parser::parser parser;
    auto files = parser.create_std_packages();
    auto* design = parser.parse_str(R"(
        entity leaf is end entity;
        architecture slow of leaf is begin end architecture;
        architecture fast of leaf is begin end architecture;
        entity middle is end entity;
        architecture rtl of middle is
            component leaf is end component;
        begin
            u_leaf : leaf;
        end architecture;
        configuration slow_mid of middle is
            for rtl
                for all : leaf use entity work.leaf(slow); end for;
            end for;
        end configuration;
        configuration fast_mid of middle is
            for rtl
                for all : leaf use entity work.leaf(fast); end for;
            end for;
        end configuration;
        entity top is end entity;
        architecture rtl of top is
            component middle is end component;
        begin
            u0 : middle;
            u1 : middle;
            direct : configuration work.fast_mid;
        end architecture;
        configuration selected of top is
            for rtl
                for u0 : middle use configuration work.slow_mid; end for;
                for others : middle use configuration work.fast_mid; end for;
            end for;
        end configuration;
        configuration alternative of top is
            for rtl
                for all : middle use configuration work.fast_mid; end for;
            end for;
        end configuration;
    )",
                                    parser::encoding::UTF_8, "devices");
    REQUIRE(design != nullptr);
    files.push_back(design);
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references("DEVICES.SELECTED");
    for(auto const& diagnostic : elab.get_diagnostics())
        UNSCOPED_INFO(diagnostic.message);
    REQUIRE(elab.get_diagnostics().empty());
    REQUIRE(vhdl_fe::validate_resolved_ast({design}).empty());
    auto selected = elab.get_elaborated_top_modules();
    REQUIRE(selected.size() == 1);
    REQUIRE(selected[0].binding.configuration_ref != nullptr);
    REQUIRE(selected[0].binding.configuration_ref->identifier == "selected");
    auto const& instances = selected[0].children;
    REQUIRE(instances.size() == 3);
    REQUIRE(instances[0].binding.architecture_ref == instances[1].binding.architecture_ref);
    for(auto const& instance : instances)
        REQUIRE(instance.children.size() == 1);
    CHECK(instances[0].children[0].binding.architecture_ref->identifier == "slow");
    CHECK(instances[1].children[0].binding.architecture_ref->identifier == "fast");
    CHECK(instances[2].children[0].binding.architecture_ref->identifier == "fast");
    REQUIRE(instances[0].children[0].binding.binding_ref != nullptr);
    CHECK(instances[0].children[0].binding.binding_ref->architecture_ref->identifier == "slow");
    auto* shared_leaf =
        std::get<ast::component_instantiation_statement*>(instances[0].binding.architecture_ref->concurrent_statements[0]->statement);
    CHECK(shared_leaf->architecture_ref->identifier == "fast");
    CHECK(shared_leaf->binding_ref == nullptr);

    elab.resolve_references("alternative", "devices");
    REQUIRE(elab.get_diagnostics().empty());
    auto const& alternative = elab.get_elaborated_top_modules();
    REQUIRE(alternative.size() == 1);
    REQUIRE(alternative[0].children.size() == 3);
    CHECK(alternative[0].children[0].children[0].binding.architecture_ref->identifier == "fast");
    CHECK(instances[0].children[0].binding.architecture_ref->identifier == "slow");
    CHECK(alternative[0].binding.entity_ref->architectures.size() == 1);

    elab.resolve_references();
    REQUIRE(elab.get_diagnostics().empty());
    auto const& defaults = elab.get_elaborated_top_modules();
    REQUIRE(defaults.size() == 1);
    CHECK(defaults[0].binding.configuration_ref == nullptr);
    CHECK(defaults[0].children[0].children[0].binding.architecture_ref->identifier == "fast");

    elab.resolve_references("missing", "devices");
    REQUIRE(elab.get_elaborated_top_modules().empty());
    REQUIRE(elab.get_diagnostics().size() == 1);
    CHECK(elab.get_diagnostics()[0].message == "cannot resolve configuration missing");
    elab.resolve_references("selected", "devices");
    REQUIRE(elab.get_diagnostics().empty());
}

TEST_CASE("binding.configuration.nested_blocks", "[binding][configuration][hierarchy]") {
    parser::parser parser;
    auto files = parser.create_std_packages();
    files.push_back(parser.parse_str(R"(
        entity leaf is end entity;
        architecture selected of leaf is begin end architecture;
        architecture fallback of leaf is begin end architecture;
        entity middle is end entity;
        architecture rtl of middle is component leaf is end component;
        begin u_leaf : leaf; end architecture;
        entity top is end entity;
        architecture rtl of top is component middle is end component;
        begin
            u_mid : middle;
            b : block
                component leaf is end component;
            begin
                u_leaf : leaf;
                direct : entity work.leaf(fallback);
            end block;
            g : for i in 0 to 1 generate
                component leaf is end component;
            begin u_leaf : leaf; end generate;
        end architecture;
        configuration selected of top is
            for rtl
                for u_mid : middle
                    use entity work.middle(rtl);
                    for rtl
                        for all : leaf use entity work.leaf(selected); end for;
                    end for;
                end for;
                for b
                    for all : leaf use entity work.leaf(selected); end for;
                end for;
                for g
                    for all : leaf use entity work.leaf(selected); end for;
                end for;
            end for;
        end configuration;
    )",
                                     parser::encoding::UTF_8, "work"));
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references("selected");
    REQUIRE(elab.get_diagnostics().empty());
    REQUIRE(vhdl_fe::validate_resolved_ast({files.back()}).empty());
    auto const& roots = elab.get_elaborated_top_modules();
    REQUIRE(roots.size() == 1);
    auto const& scopes = roots[0].children;
    REQUIRE(scopes.size() == 3);
    for(auto const& scope : scopes) {
        REQUIRE_FALSE(scope.children.empty());
        REQUIRE(scope.children[0].binding.architecture_ref != nullptr);
        CHECK(scope.children[0].binding.architecture_ref->identifier == "selected");
    }
    REQUIRE(scopes[1].children.size() == 2);
    CHECK(scopes[1].children[1].binding.architecture_ref->identifier == "fallback");
}

TEST_CASE("binding.configuration.open_and_local_specifications", "[binding][configuration][hierarchy]") {
    parser::parser parser;
    auto files = parser.create_std_packages();
    auto* design = parser.parse_str(R"(
        entity leaf is end entity;
        architecture chosen of leaf is begin end architecture;
        architecture fallback of leaf is begin end architecture;
        entity top is end entity;
        architecture rtl of top is
            component leaf is end component;
            for u0 : leaf use entity work.leaf(chosen);
            for others : leaf use open;
        begin
            u0 : leaf;
            u1 : leaf;
        end architecture;
        configuration selected of top is
            for rtl
                for u0 : leaf use open; end for;
                for others : leaf use entity work.leaf(chosen); end for;
            end for;
        end configuration;
    )",
                                    parser::encoding::UTF_8, "work");
    files.push_back(design);
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references();
    REQUIRE(elab.get_diagnostics().empty());
    REQUIRE(vhdl_fe::validate_resolved_ast({design}).empty());
    auto const& defaults = elab.get_elaborated_top_modules();
    REQUIRE(defaults.size() == 1);
    REQUIRE(defaults[0].children.size() == 2);
    CHECK(defaults[0].children[0].binding.architecture_ref->identifier == "chosen");
    CHECK(defaults[0].children[1].is_open);
    CHECK(defaults[0].children[1].binding.entity_ref == nullptr);

    elab.resolve_references("selected");
    REQUIRE(elab.get_diagnostics().empty());
    auto const& selected = elab.get_elaborated_top_modules();
    REQUIRE(selected.size() == 1);
    REQUIRE(selected[0].children.size() == 2);
    CHECK(selected[0].children[0].is_open);
    CHECK(selected[0].children[0].binding.entity_ref == nullptr);
    CHECK(selected[0].children[0].children.empty());
    CHECK_FALSE(selected[0].children[1].is_open);
    REQUIRE(selected[0].children[1].binding.architecture_ref != nullptr);
    CHECK(selected[0].children[1].binding.architecture_ref->identifier == "chosen");
}

TEST_CASE("binding.configuration.invalid_selectors", "[binding][configuration][hierarchy]") {
    parser::parser parser;
    auto files = parser.create_std_packages();
    std::string configurations;
    SECTION("unknown instance label") { configurations = "for missing : leaf use entity work.leaf(rtl); end for;"; }
    SECTION("overlapping selectors") {
        configurations = "for u0 : leaf use entity work.leaf(rtl); end for; "
                         "for all : leaf use entity work.leaf(rtl); end for;";
    }
    files.push_back(parser.parse_str(R"(
        entity leaf is end entity;
        architecture rtl of leaf is begin end architecture;
        entity top is end entity;
        architecture rtl of top is component leaf is end component;
        begin u0 : leaf; end architecture;
        configuration selected of top is for rtl
    )" + configurations + " end for; end configuration;",
                                     parser::encoding::UTF_8, "work"));
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references("selected");
    REQUIRE(elab.get_diagnostics().size() == 1);
    CHECK(elab.get_diagnostics()[0].message == (configurations.find("missing") != std::string::npos
                                                    ? "cannot resolve configured instance: missing"
                                                    : "overlapping component configurations for instance: u0"));
}

TEST_CASE("binding.configuration.recursive_hierarchy", "[binding][configuration][hierarchy]") {
    parser::parser parser;
    auto files = parser.create_std_packages();
    files.push_back(parser.parse_str(R"(
        entity top is end entity;
        architecture rtl of top is component top is end component;
        begin u_self : top; end architecture;
        configuration selected of top is for rtl end for; end configuration;
    )",
                                     parser::encoding::UTF_8, "work"));
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references("selected");
    REQUIRE(elab.get_diagnostics().size() == 1);
    CHECK(elab.get_diagnostics()[0].message == "recursive instance hierarchy is not supported: u_self");
    REQUIRE(elab.get_elaborated_top_modules().size() == 1);
    REQUIRE(elab.get_elaborated_top_modules()[0].children.size() == 1);
    CHECK(elab.get_elaborated_top_modules()[0].children[0].children.empty());
}

TEST_CASE("binding.configuration.mapped_component", "[binding][configuration][hierarchy]") {
    parser::parser parser;
    auto files = parser.create_std_packages();
    files.push_back(parser.parse_str(R"(
        entity impl is
            generic (width : integer := 1);
            port (a : in bit);
        end entity;
        architecture rtl of impl is begin end architecture;
        entity top is end entity;
        architecture rtl of top is
            signal input : bit;
            component socket is
                generic (n : integer := 1);
                port (p : in bit);
            end component;
        begin
            u0 : socket generic map (n => 4) port map (p => input);
        end architecture;
        configuration selected of top is
            for rtl
                for all : socket
                    use entity work.impl(rtl) generic map (width => n) port map (a => p);
                end for;
            end for;
        end configuration;
    )",
                                     parser::encoding::UTF_8, "work"));
    vhdl_fe::elaborator elab(parser);
    elab.add_design_files(files);
    elab.resolve_references("selected");
    REQUIRE(elab.get_diagnostics().empty());
    auto const& roots = elab.get_elaborated_top_modules();
    REQUIRE(roots.size() == 1);
    REQUIRE(roots[0].children.size() == 1);
    REQUIRE(vhdl_fe::validate_elaborated_hierarchy(roots).empty());
    auto const& inst = roots[0].children[0].binding;
    REQUIRE(inst.entity_ref != nullptr);
    CHECK(inst.entity_ref->identifier == "impl");
    REQUIRE(inst.component_ref != nullptr);
    CHECK(inst.component_ref->identifier == "socket");
    REQUIRE(inst.binding_ref != nullptr);
    REQUIRE(inst.binding_ref->generic_map.size() == 1);
    REQUIRE(inst.binding_ref->port_map.size() == 1);
    auto* generic = inst.binding_ref->generic_map[0];
    auto* port = inst.binding_ref->port_map[0];
    CHECK(generic->formal_name == "width");
    CHECK(port->formal_name == "a");
    auto* generic_expr = std::get<ast::simple_expression*>(generic->act_designator->expr);
    auto* port_expr = std::get<ast::simple_expression*>(port->act_designator->expr);
    CHECK(std::get<ast::name_node*>(generic_expr->first_primary)->resolved_ref ==
          std::visit([](auto* ref) -> ast::declaration_ref { return ref; }, inst.component_ref->generic_list[0]));
    CHECK(std::get<ast::name_node*>(port_expr->first_primary)->resolved_ref ==
          std::visit([](auto* ref) -> ast::declaration_ref { return ref; }, inst.component_ref->port_list[0]));
    auto invalid = roots;
    invalid[0].children[0].binding.architecture_ref = nullptr;
    auto validation = vhdl_fe::validate_elaborated_hierarchy(invalid);
    REQUIRE(validation.size() == 1);
    CHECK(validation[0].message == "unresolved component binding architecture: socket");
}
