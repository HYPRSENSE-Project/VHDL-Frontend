// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MINRES Technologies GmbH

#pragma once

#include "elaborator.h"
#include <algorithm>
#include <cctype>
#include <string>
#include <type_traits>
#include <unordered_set>

namespace vhdl_fe {
struct linker {
    elaborator& elab;

    explicit linker(elaborator& elab_)
    : elab(elab_) {}

    void run(const std::string& configuration, const std::string& library) {
        for(const auto& unit : elab.secondary_units) {
            std::visit(
                [this](auto* node) {
                    if(!node)
                        return;
                    using T = std::decay_t<decltype(*node)>;
                    if constexpr(std::is_same_v<T, ast::architecture_body>) {
                        link_concurrent_statements(file_lib(node->my_file), node->concurrent_statements);
                    }
                },
                unit);
        }
        if(!configuration.empty()) {
            elab.selected_configuration = elab.find_configuration(library, configuration);
            if(!elab.selected_configuration)
                return;
            elaborated_instance root;
            root.label = elab.selected_configuration->identifier;
            root.binding.unit_kind = ast::instantiated_unit_kind_e::CONFIGURATION;
            root.binding.unit_name = configuration;
            root.binding.configuration_ref = elab.selected_configuration;
            expand_instance(root);
            elab.elaborated_top_modules.push_back(std::move(root));
        } else {
            for(auto* entity : elab.get_top_modules()) {
                if(entity->architectures.empty())
                    continue;
                elaborated_instance root;
                root.label = entity->identifier;
                root.binding.unit_kind = ast::instantiated_unit_kind_e::ENTITY;
                root.binding.unit_name = entity->identifier;
                root.binding.entity_ref = entity;
                root.binding.architecture_ref = entity->architectures.back();
                expand_instance(root);
                elab.elaborated_top_modules.push_back(std::move(root));
            }
        }
    }

private:
    static std::string file_lib(const ast::design_file* file) { return file && !file->lib_name.empty() ? file->lib_name : "work"; }

    std::unordered_set<ast::architecture_body*> active_architectures;

    static std::string lower(std::string value) {
        std::transform(value.begin(), value.end(), value.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
        return value;
    }

    static std::string key(const std::string& lib, const std::string& name) { return lower(lib) + "." + lower(name); }

    void error(const std::string& message) { elab.add_diagnostic(ast::error_data::error_kind_t::ELABORATIONERROR, message); }

    // Match declaration identity as well as label: a nested component with the
    // same spelling is a different component, and direct entities are excluded.
    ast::component_configuration* component_configuration(ast::block_configuration* block,
                                                          const ast::component_instantiation_statement& inst, const std::string& label) {
        if(!block || inst.unit_kind != ast::instantiated_unit_kind_e::COMPONENT || !inst.component_ref)
            return nullptr;
        ast::component_configuration* others = nullptr;
        ast::component_configuration* matched = nullptr;
        for(auto& item : block->configuration_items) {
            auto ptr = std::get_if<ast::component_configuration*>(&item);
            if(!ptr || !*ptr || !(*ptr)->component_spec)
                continue;
            auto* config = *ptr;
            if(config->component_spec->component_ref != inst.component_ref)
                continue;
            for(const auto& selector : config->component_spec->instantiations) {
                auto name = lower(selector);
                if(name == "others") {
                    others = config;
                } else if(name == "all" || name == lower(label)) {
                    if(matched && matched != config)
                        error("overlapping component configurations for instance: " + label);
                    matched = config;
                }
            }
        }
        return matched ? matched : others;
    }

    ast::block_configuration* nested_configuration(ast::block_configuration* block, const std::string& label) {
        if(block) {
            for(auto& item : block->configuration_items) {
                auto ptr = std::get_if<ast::block_configuration*>(&item);
                if(ptr && *ptr && (*ptr)->block_spec && lower((*ptr)->block_spec->label) == lower(label))
                    return *ptr;
            }
        }
        return nullptr;
    }

    void expand_instance(elaborated_instance& instance, ast::block_configuration* nested = nullptr) {
        auto& inst = instance.binding;
        if(instance.is_open)
            return;
        if(inst.configuration_ref) {
            bind_from_configuration(&inst, inst.configuration_ref);
            if(!nested)
                nested = inst.configuration_ref->block_config;
        }
        // A component configuration may provide its architecture in a nested
        // block rather than in the binding indication.
        if(nested && nested->block_spec && inst.entity_ref)
            inst.architecture_ref =
                elab.find_architecture(file_lib(inst.entity_ref->my_file), inst.entity_ref->identifier, nested->block_spec->label);
        auto* arch = inst.architecture_ref;
        if(!arch)
            return;
        if(!active_architectures.insert(arch).second) {
            error("recursive instance hierarchy is not supported: " + instance.label);
            return;
        }
        expand_statements(instance.children, file_lib(arch->my_file), arch->concurrent_statements, nested);
        active_architectures.erase(arch);
    }

    void validate_selectors(ast::block_configuration* block, const std::vector<ast::concurrent_statement*>& statements) {
        if(!block)
            return;
        for(auto& item : block->configuration_items) {
            auto ptr = std::get_if<ast::component_configuration*>(&item);
            if(!ptr || !*ptr || !(*ptr)->component_spec || !(*ptr)->component_spec->component_ref)
                continue;
            auto* spec = (*ptr)->component_spec;
            for(const auto& selector : spec->instantiations) {
                if(lower(selector) == "all" || lower(selector) == "others")
                    continue;
                const bool found = std::any_of(statements.begin(), statements.end(), [spec, &selector](auto* stmt) {
                    if(!stmt)
                        return false;
                    auto inst = std::get_if<ast::component_instantiation_statement*>(&stmt->statement);
                    return inst && *inst && (*inst)->unit_kind == ast::instantiated_unit_kind_e::COMPONENT &&
                           (*inst)->component_ref == spec->component_ref &&
                           lower(stmt->label.empty() ? (*inst)->label : stmt->label) == lower(selector);
                });
                if(!found)
                    error("cannot resolve configured instance: " + selector);
            }
        }
    }

    void expand_statements(std::vector<elaborated_instance>& children, const std::string& lib,
                           const std::vector<ast::concurrent_statement*>& statements, ast::block_configuration* block) {
        validate_selectors(block, statements);
        for(auto* stmt : statements) {
            if(!stmt)
                continue;
            std::visit(
                [this, &children, &lib, stmt, block](auto* node) {
                    if(!node)
                        return;
                    using T = std::decay_t<decltype(*node)>;
                    elaborated_instance child;
                    child.source = stmt;
                    child.label = stmt->label;
                    if constexpr(std::is_same_v<T, ast::component_instantiation_statement>) {
                        child.binding = *node;
                        child.is_open = node->binding_ref && node->binding_ref->type == ast::entity_aspect_e::OPEN;
                        if(child.label.empty())
                            child.label = node->label;
                        auto* config = component_configuration(block, *node, child.label);
                        if(config && config->binding) {
                            child.binding.binding_ref = config->binding;
                            child.is_open = config->binding->type == ast::entity_aspect_e::OPEN;
                            child.binding.entity_ref = config->binding->entity_ref;
                            child.binding.architecture_ref = config->binding->architecture_ref;
                            child.binding.configuration_ref = config->binding->configuration_ref;
                        }
                        if(!child.is_open && !child.binding.entity_ref && !child.binding.configuration_ref) {
                            bind_by_component_name(lib, &child.binding);
                            if(!child.binding.entity_ref && child.binding.component_ref)
                                error("cannot resolve entity " + child.binding.component_ref->identifier);
                        }
                        if(!child.is_open && child.binding.entity_ref && !child.binding.architecture_ref &&
                           !child.binding.configuration_ref)
                            child.binding.architecture_ref = elab.find_architecture(file_lib(child.binding.entity_ref->my_file),
                                                                                    child.binding.entity_ref->identifier, {});
                        expand_instance(child, config ? config->block_config : nullptr);
                        children.push_back(std::move(child));
                    } else if constexpr(std::is_same_v<T, ast::block_statement>) {
                        expand_statements(child.children, lib, node->concurrent_statements, nested_configuration(block, child.label));
                        children.push_back(std::move(child));
                    } else if constexpr(std::is_same_v<T, ast::for_generate_statement>) {
                        expand_statements(child.children, lib, node->body.concurrent_statements, nested_configuration(block, child.label));
                        children.push_back(std::move(child));
                    } else if constexpr(std::is_same_v<T, ast::if_generate_statement>) {
                        auto* nested = nested_configuration(block, child.label);
                        for(auto* clause : node->clauses) {
                            if(clause)
                                expand_statements(child.children, lib, clause->body.concurrent_statements, nested);
                        }
                        expand_statements(child.children, lib, node->else_body.concurrent_statements, nested);
                        children.push_back(std::move(child));
                    } else if constexpr(std::is_same_v<T, ast::case_generate_statement>) {
                        for(auto* alt : node->alternatives) {
                            if(alt)
                                expand_statements(child.children, lib, alt->body.concurrent_statements,
                                                  nested_configuration(block, child.label));
                        }
                        children.push_back(std::move(child));
                    }
                },
                stmt->statement);
        }
    }

    void bind_from_configuration(ast::component_instantiation_statement* inst, ast::configuration_declaration* config) {
        if(!inst || !config)
            return;

        if(config->entity_ref)
            inst->entity_ref = config->entity_ref;

        std::string architecture_name;
        if(config->block_config && config->block_config->block_spec)
            architecture_name = config->block_config->block_spec->label;

        inst->architecture_ref = elab.find_architecture(file_lib(config->my_file), config->name, architecture_name);
        if(!inst->entity_ref && inst->architecture_ref)
            inst->entity_ref = inst->architecture_ref->primary_ref;
    }

    void bind_by_component_name(const std::string& lib, ast::component_instantiation_statement* inst) {
        if(!inst || !inst->component_ref)
            return;

        auto it = elab.entities_by_key.find(key(lib, inst->component_ref->identifier));
        inst->entity_ref = it == elab.entities_by_key.end() ? nullptr : it->second;
        if(inst->entity_ref) {
            auto architectures =
                elab.architectures_by_entity_key.find(key(file_lib(inst->entity_ref->my_file), inst->entity_ref->identifier));
            if(architectures != elab.architectures_by_entity_key.end() && !architectures->second.empty())
                inst->architecture_ref = architectures->second.back();
        }
    }

    void link_component_instantiation(const std::string& lib, ast::component_instantiation_statement* inst) {
        if(!inst)
            return;

        if(inst->binding_ref && inst->binding_ref->type == ast::entity_aspect_e::OPEN)
            return;

        if(inst->unit_kind == ast::instantiated_unit_kind_e::CONFIGURATION && !inst->configuration_ref)
            inst->configuration_ref = elab.find_configuration(lib, inst->unit_name);

        if(inst->configuration_ref)
            bind_from_configuration(inst, inst->configuration_ref);
        else if(inst->unit_kind == ast::instantiated_unit_kind_e::COMPONENT && !inst->entity_ref)
            bind_by_component_name(lib, inst);

        if(inst->entity_ref)
            elab.instantiated_entities.insert(inst->entity_ref);
    }

    void link_generate_body(const std::string& lib, const ast::generate_statement_body& body) {
        link_concurrent_statements(lib, body.concurrent_statements);
    }

    void link_concurrent_statement(const std::string& lib, ast::concurrent_statement* stmt) {
        if(!stmt)
            return;

        std::visit(
            [this, &lib](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::component_instantiation_statement>) {
                    link_component_instantiation(lib, node);
                } else if constexpr(std::is_same_v<T, ast::block_statement>) {
                    link_concurrent_statements(lib, node->concurrent_statements);
                } else if constexpr(std::is_same_v<T, ast::for_generate_statement>) {
                    link_generate_body(lib, node->body);
                } else if constexpr(std::is_same_v<T, ast::if_generate_statement>) {
                    for(auto* clause : node->clauses) {
                        if(clause)
                            link_generate_body(lib, clause->body);
                    }
                    link_generate_body(lib, node->else_body);
                } else if constexpr(std::is_same_v<T, ast::case_generate_statement>) {
                    for(auto* alt : node->alternatives) {
                        if(alt)
                            link_generate_body(lib, alt->body);
                    }
                }
            },
            stmt->statement);
    }

    void link_concurrent_statements(const std::string& lib, const std::vector<ast::concurrent_statement*>& statements) {
        for(auto* stmt : statements)
            link_concurrent_statement(lib, stmt);
    }
};
} // namespace vhdl_fe
