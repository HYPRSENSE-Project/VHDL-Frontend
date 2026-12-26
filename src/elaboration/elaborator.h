// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MINRES Technologies GmbH

#pragma once

#include "error_data.h"
#include <ast_nodes.h>
#include <mutex>
#include <parser.h>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

namespace vhdl_fe {

struct elaboration_diagnostic {
    enum class severity_e { WARNING, ERROR };

    severity_e severity{severity_e::ERROR};
    std::string message;
};

// Effective bindings belong to an instance, not to the shared architecture AST.
// Block/generate scopes have source set and no entity binding. Generate bodies
// are represented structurally; generic evaluation and loop unrolling are separate.
struct elaborated_instance {
    std::string label;
    const ast::concurrent_statement* source{nullptr};
    ast::component_instantiation_statement binding{};
    bool is_open{false};
    std::vector<elaborated_instance> children;
};

struct elaborator {
    elaborator(parser::parser& p);

    void add_design_files(std::vector<ast::design_file*> const&);
    void resolve_references(const std::string& configuration = {}, const std::string& library = "work");
    // Valid until the next resolve_references() call. AST pointers remain parser-owned.
    const std::vector<elaborated_instance>& get_elaborated_top_modules() const { return elaborated_top_modules; }

    std::vector<ast::entity_declaration*> get_top_modules() const;
    const std::vector<ast::error_data>& get_diagnostics() const;

private:
    friend struct reference_resolver;
    friend struct linker;
    void add_diagnostic(ast::error_data::error_kind_t kind, std::string message);
    // void link_primary_and_secondary_units();

    ast::entity_declaration* find_entity(const std::string& lib_name, const std::string& name);
    ast::architecture_body* find_architecture(const std::string& lib_name, const std::string& entity_name,
                                              const std::string& architecture_name);
    std::vector<ast::architecture_body*> find_architectures_for_entity(const std::string& lib_name, const std::string& entity_name);
    ast::configuration_declaration* find_configuration(const std::string& lib_name, const std::string& name);
    ast::package_declaration* find_package(const std::string& lib_name, const std::string& name);
    ast::context_declaration* find_context(const std::string& lib_name, const std::string& name);

    parser::parser& parser;

    std::unordered_map<std::string, std::vector<ast::design_file*>> files_by_lib;
    std::vector<ast::unit_item> primary_units;
    std::vector<ast::unit_item> secondary_units;

    std::unordered_map<std::string, ast::entity_declaration*> entities_by_key;
    std::unordered_map<std::string, std::vector<ast::architecture_body*>> architectures_by_entity_key;
    std::unordered_map<std::string, ast::architecture_body*> architectures_by_key;
    std::unordered_map<std::string, ast::configuration_declaration*> configurations_by_key;
    std::unordered_map<std::string, ast::package_declaration*> packages_by_key;
    std::unordered_map<std::string, ast::package_instantiation_declaration*> package_instances_by_key;
    std::unordered_map<std::string, ast::package_body*> package_bodies_by_key;
    std::unordered_map<std::string, ast::context_declaration*> contexts_by_key;

    std::vector<elaborated_instance> elaborated_top_modules;
    ast::configuration_declaration* selected_configuration{nullptr};
    std::unordered_set<ast::entity_declaration*> instantiated_entities;
    std::vector<ast::error_data> diagnostics;
    size_t registration_diagnostic_count{0};
    std::mutex files_mtx;
};
} // namespace vhdl_fe
