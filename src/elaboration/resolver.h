// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MINRES Technologies GmbH

#pragma once

#include "ast_nodes.h"
#include "elaborator.h"
#include <algorithm>
#include <cctype>
#include <sstream>
#include <string_view>
#include <type_traits>
#include <variant>

namespace vhdl_fe {
namespace {

template <class... Ts> struct overloaded : Ts... {
    using Ts::operator()...;
};
template <class... Ts> overloaded(Ts...) -> overloaded<Ts...>;

std::string trim(std::string_view value) {
    size_t first = 0;
    while(first < value.size() && std::isspace(static_cast<unsigned char>(value[first])))
        ++first;
    size_t last = value.size();
    while(last > first && std::isspace(static_cast<unsigned char>(value[last - 1])))
        --last;
    return std::string(value.substr(first, last - first));
}

std::string canonicalize(std::string_view value) {
    auto out = trim(value);
    std::transform(out.begin(), out.end(), out.begin(), [](unsigned char c) { return static_cast<char>(std::tolower(c)); });
    return out;
}

std::vector<std::string> split_name(std::string_view name) {
    std::vector<std::string> parts;
    std::string text(name);
    size_t begin = 0;
    while(begin <= text.size()) {
        auto end = text.find('.', begin);
        auto part = canonicalize(std::string_view(text).substr(begin, end == std::string::npos ? std::string::npos : end - begin));
        if(!part.empty())
            parts.emplace_back(std::move(part));
        if(end == std::string::npos)
            break;
        begin = end + 1;
    }
    return parts;
}

std::string make_key(const std::string& lib, const std::string& name) { return canonicalize(lib) + "." + canonicalize(name); }

std::string make_arch_key(const std::string& lib, const std::string& entity_name, const std::string& architecture_name) {
    return canonicalize(lib) + "." + canonicalize(entity_name) + "." + canonicalize(architecture_name);
}

std::string file_lib(const ast::design_file* file) { return file && !file->lib_name.empty() ? canonicalize(file->lib_name) : "work"; }

std::pair<std::string, std::string> library_and_design_name(const std::string& lib_name, const std::string& name) {
    auto parts = split_name(name);
    if(parts.empty())
        return {canonicalize(lib_name), {}};
    if(parts.size() >= 2)
        return {parts[0] == "work" ? canonicalize(lib_name) : parts[0], parts[1]};
    return {canonicalize(lib_name), parts[0]};
}

std::string full_selected_name(const ast::used_package* used) {
    if(!used)
        return {};
    std::ostringstream oss;
    oss << used->identifier;
    for(const auto& suffix : used->suffixes)
        oss << '.' << suffix;
    return oss.str();
}

std::string full_selected_name(const ast::selected_name* selected) {
    if(!selected)
        return {};
    if(selected->suffix.empty())
        return selected->identifier;
    return selected->identifier + "." + selected->suffix;
}

bool is_all_name(const std::string& value) { return canonicalize(value) == "all"; }
bool is_others_name(const std::string& value) { return canonicalize(value) == "others"; }

bool looks_like_literal(const std::string& text) {
    auto value = canonicalize(text);
    if(value.empty())
        return true;
    if(value == "null" || value == "others")
        return true;
    if(std::isdigit(static_cast<unsigned char>(value.front())))
        return true;
    return value.find('"') != std::string::npos || value.find('\'') != std::string::npos;
}

std::string name_text(const ast::name_node* node) {
    if(!node)
        return {};
    if(!node->prefix)
        return node->value;
    auto prefix = name_text(node->prefix);
    if(node->kind == ast::name_kind_e::SELECTED)
        return prefix + "." + node->value;
    return prefix;
}

std::string type_mark_text(const ast::type_mark* node) {
    if(node)
        return node->name->value;
    return std::string();
}

template <typename T> T* ref_as(const ast::declaration_ref& ref) {
    if(auto ptr = std::get_if<T*>(&ref))
        return *ptr;
    return nullptr;
}

bool empty_ref(const ast::declaration_ref& ref) { return std::holds_alternative<std::monostate>(ref); }

template <typename T> void append_unique(std::vector<T*>& values, T* value) {
    if(!value)
        return;
    if(std::find(values.begin(), values.end(), value) == values.end())
        values.push_back(value);
}

} // namespace

struct reference_resolver {
    struct scope {
        scope* parent{nullptr};
        std::string lib{"work"};
        ast::type_mark* return_type{nullptr};
        std::vector<ast::use_clause*> use_clauses;
        std::vector<ast::configuration_specification*> configuration_specs;
        std::unordered_map<std::string, std::vector<ast::declaration_ref>> symbols;
        scope(scope* parent)
        : parent(parent)
        , lib(parent->lib)
        , return_type(parent->return_type) {}
        scope(std::string const& lib_name)
        : lib(lib_name) {}
        scope() = default;
    };

    elaborator& elab;

    explicit reference_resolver(elaborator& elab_)
    : elab(elab_) {}

    void run() {
        for(const auto& unit : elab.primary_units) {
            std::visit(
                [this](auto* node) {
                    if(!node)
                        return;
                    using T = std::decay_t<decltype(*node)>;
                    if constexpr(std::is_same_v<T, ast::package_declaration>)
                        resolve_package(node);
                },
                unit);
        }
        for(const auto& unit : elab.primary_units) {
            std::visit(
                [this](auto* node) {
                    if(!node)
                        return;
                    using T = std::decay_t<decltype(*node)>;
                    if constexpr(std::is_same_v<T, ast::context_declaration>)
                        resolve_context(node);
                },
                unit);
        }
        for(const auto& unit : elab.primary_units) {
            std::visit(
                [this](auto* node) {
                    if(!node)
                        return;
                    using T = std::decay_t<decltype(*node)>;
                    if constexpr(std::is_same_v<T, ast::entity_declaration>)
                        resolve_entity(node);
                    else if constexpr(std::is_same_v<T, ast::package_instantiation_declaration>)
                        resolve_package_instantiation(node);
                    else if constexpr(std::is_same_v<T, ast::configuration_declaration>)
                        node->entity_ref = elab.find_entity(file_lib(node->my_file), node->name);
                    else if constexpr(std::is_same_v<T, ast::context_reference>)
                        resolve_context_reference(node, "work");
                },
                unit);
        }
        for(const auto& unit : elab.secondary_units) {
            std::visit(
                [this](auto* node) {
                    if(!node)
                        return;
                    using T = std::decay_t<decltype(*node)>;
                    if constexpr(std::is_same_v<T, ast::architecture_body>)
                        resolve_architecture(node);
                    else if constexpr(std::is_same_v<T, ast::package_body>)
                        resolve_package_body(node);
                },
                unit);
        }
        // Configuration scopes depend on declarations in the configured architectures.
        // Register their entity references above so direct configuration instances can
        // still resolve their interfaces while the architectures are being visited.
        for(const auto& unit : elab.primary_units) {
            if(auto config = std::get_if<ast::configuration_declaration*>(&unit); config && *config)
                resolve_configuration(*config);
        }
    }

    void insert(scope& sc, const std::string& name, ast::declaration_ref ref) {
        const auto key = canonicalize(name);
        if(key.empty() || empty_ref(ref))
            return;
        auto& refs = sc.symbols[key];
        if(std::find(std::begin(refs), std::end(refs), ref) == std::end(refs))
            refs.push_back(ref);
    }

    ast::declaration_ref lookup(scope& sc, const std::string& name) {
        auto parts = split_name(name);
        if(parts.empty())
            return {};
        if(parts.size() > 1) {
            // A selected record element is an object name, not a library unit.
            auto object = lookup(sc, parts[0]);
            if(!empty_ref(object)) {
                for(size_t i = 1; i < parts.size(); ++i) {
                    auto* type = ref_as<ast::type_declaration>(lookup(sc, declaration_type(sc, object)));
                    auto* record = type ? std::get_if<ast::record_type_definition*>(&type->type) : nullptr;
                    if(!record || !*record)
                        return {};
                    object = {};
                    for(auto* element : (*record)->element_declarations)
                        if(canonicalize(element->identifier) == parts[i]) {
                            object = element;
                            break;
                        }
                    if(empty_ref(object))
                        return {};
                }
                return object;
            }
            return lookup_qualified(sc.lib, name);
        }
        const auto key = parts[0];
        for(scope* current = &sc; current; current = current->parent) {
            auto it = current->symbols.find(key);
            if(it != current->symbols.end() && !it->second.empty()) {
                if(it->second.size() > 1) {
                    elab.add_diagnostic(ast::error_data::error_kind_t::ELABORATIONERROR, "ambiguous reference: " + name);
                    return {};
                }
                return it->second.front();
            }
        }
        if(auto imported = lookup_in_use_clauses(sc, key); !empty_ref(imported))
            return imported;
        return {};
    }

    ast::declaration_ref lookup_qualified(const std::string& lib_name, const std::string& name) {
        auto parts = split_name(name);
        if(parts.empty() || parts.size() == 1) {
            return {};
        }
        if(parts.size() == 2) {
            if(auto* entity = elab.find_entity(lib_name, name))
                return entity;
            if(auto* package = elab.find_package(lib_name, name))
                return package;
            if(auto* context = elab.find_context(lib_name, name))
                return context;
            if(auto* config = elab.find_configuration(lib_name, name))
                return config;
            return {};
        }
        if(parts.size() >= 3) {
            const auto package_name = parts[0] + "." + parts[1];
            if(auto* package = elab.find_package(lib_name, package_name)) {
                if(is_all_name(parts[2]))
                    return package;
                return lookup_in_package(package, parts[2]);
            }
        }
        return {};
    }

    ast::declaration_ref lookup_in_use_clauses(scope& sc, const std::string& name) {
        for(scope* current = &sc; current; current = current->parent) {
            for(auto* use : current->use_clauses) {
                if(!use)
                    continue;
                resolve_use_clause(use, current->lib);
                for(auto* clause : use->clauses) {
                    if(!clause)
                        continue;
                    if(!clause->suffixes.empty() && is_all_name(clause->suffixes.back()) && clause->package_ref) {
                        auto ref = lookup_in_package(clause->package_ref, name);
                        if(!empty_ref(ref))
                            return ref;
                    } else if(!empty_ref(clause->selected_ref)) {
                        const auto parts = split_name(full_selected_name(clause));
                        if(!parts.empty() && parts.back() == name)
                            return clause->selected_ref;
                    }
                }
            }
        }
        return {};
    }

    ast::declaration_ref lookup_in_package(ast::package_declaration* package, const std::string& name) {
        if(!package)
            return {};
        scope package_scope;
        package_scope.lib = file_lib(package->my_file);
        insert_interfaces(package_scope, package->generic_list);
        insert_declarations(package_scope, package->declarations);
        auto it = package_scope.symbols.find(canonicalize(name));
        if(it == package_scope.symbols.end() || it->second.empty())
            return {};
        if(it->second.size() > 1)
            return {};
        return it->second.front();
    }

    void resolve_use_clause(ast::use_clause* use, const std::string& lib_name) {
        if(!use)
            return;
        for(auto* clause : use->clauses) {
            if(!clause || clause->package_ref || !std::holds_alternative<std::monostate>(clause->selected_ref))
                continue;
            auto parts = split_name(full_selected_name(clause));
            if(parts.empty())
                continue;
            if(parts.size() >= 3) {
                if(is_all_name(parts.back())) {
                    clause->package_ref = elab.find_package(lib_name, parts[0] + "." + parts[1]);
                    continue;
                } else {
                    clause->package_ref = elab.find_package(lib_name, parts[0] + "." + parts[1]);
                    if(clause->package_ref)
                        clause->selected_ref = lookup_in_package(clause->package_ref, parts[2]);
                    continue;
                }
            }
            if(parts.size() == 2) {
                clause->selected_ref = lookup_qualified(lib_name, full_selected_name(clause));
            }
        }
    }

    void resolve_context_reference(ast::context_reference* ref, const std::string& lib_name) {
        if(!ref)
            return;
        for(auto& selected : ref->selected_names) {
            if(auto* context = elab.find_context(lib_name, full_selected_name(selected)))
                selected->resolved_ref = context;
        }
    }

    void apply_unit_use_clauses(scope& sc, const std::vector<ast::use_clause*>& clauses) {
        sc.use_clauses = clauses;
        auto use_std = elab.parser.anf.create<ast::use_clause>();
        use_std->clauses.emplace_back(elab.parser.anf.create<ast::used_package>());
        use_std->clauses.back()->identifier = "std";
        use_std->clauses.back()->suffixes.emplace_back("standard");
        use_std->clauses.back()->suffixes.emplace_back("all");
        sc.use_clauses.push_back(use_std);
        for(auto* use : sc.use_clauses) {
            if(!use)
                continue;
            resolve_use_clause(use, sc.lib);
            for(auto* clause : use->clauses) {
                if(!clause)
                    continue;
                if(!empty_ref(clause->selected_ref)) {
                    const auto& name = clause->suffixes.empty() ? clause->identifier : clause->suffixes.back();
                    insert(sc, name, clause->selected_ref);
                } else if(clause->package_ref && !clause->suffixes.empty() && is_all_name(clause->suffixes.back())) {
                    insert_interfaces(sc, clause->package_ref->generic_list);
                    insert_declarations(sc, clause->package_ref->declarations);
                }
            }
        }
    }

    void resolve_entity(ast::entity_declaration* entity) {
        scope sc;
        sc.lib = file_lib(entity->my_file);
        apply_unit_use_clauses(sc, entity->packages_in_scope);
        insert_interfaces(sc, entity->generic_list);
        insert_interfaces(sc, entity->port_list);
        insert_declarations(sc, entity->entity_declarative_items);
        resolve_interfaces(sc, entity->generic_list);
        resolve_interfaces(sc, entity->port_list);
        resolve_declarations(sc, entity->entity_declarative_items);
        for(auto* stmt : entity->entity_statements)
            resolve_entity_statement(sc, stmt);
    }

    void resolve_architecture(ast::architecture_body* arch) {
        scope root_sc(file_lib(arch->my_file));
        apply_unit_use_clauses(root_sc, arch->packages_in_scope);
        arch->primary_ref = elab.find_entity(root_sc.lib, name_text(arch->primary));
        scope prim_sc(&root_sc);
        if(arch->primary_ref) {
            append_unique(arch->primary_ref->architectures, arch);
            insert_interfaces(prim_sc, arch->primary_ref->generic_list);
            insert_interfaces(prim_sc, arch->primary_ref->port_list);
            insert_declarations(prim_sc, arch->primary_ref->entity_declarative_items);
        }
        scope sc(&prim_sc);
        insert_declarations(sc, arch->block_declarative_items);
        resolve_declarations(sc, arch->block_declarative_items);
        for(auto* stmt : arch->concurrent_statements)
            resolve_concurrent_statement(sc, stmt);
    }

    void resolve_package(ast::package_declaration* package) {
        scope root_scope(file_lib(package->my_file));
        apply_unit_use_clauses(root_scope, package->packages_in_scope);
        scope sc(&root_scope);
        insert_interfaces(sc, package->generic_list);
        insert_declarations(sc, package->declarations);
        resolve_interfaces(sc, package->generic_list);
        resolve_associations(sc, package->generic_map, sc, nullptr);
        resolve_declarations(sc, package->declarations);
    }

    void resolve_package_body(ast::package_body* body) {
        scope root_scope(file_lib(body->my_file));
        apply_unit_use_clauses(root_scope, body->packages_in_scope);
        scope sc(&root_scope);
        body->package_ref = elab.find_package(sc.lib, body->identifier);
        if(body->package_ref) {
            append_unique(body->package_ref->body, body);
            insert_interfaces(sc, body->package_ref->generic_list);
            insert_declarations(sc, body->package_ref->declarations);
        }
        insert_declarations(sc, body->declarative_items);
        resolve_declarations(sc, body->declarative_items);
    }

    void resolve_package_instantiation(ast::package_instantiation_declaration* inst) {
        scope sc;
        sc.lib = file_lib(inst->my_file);
        apply_unit_use_clauses(sc, inst->packages_in_scope);
        inst->target_package_ref = elab.find_package(sc.lib, name_text(inst->target_name));
        scope formal_scope;
        formal_scope.lib = sc.lib;
        if(inst->target_package_ref)
            insert_interfaces(formal_scope, inst->target_package_ref->generic_list);
        resolve_associations(sc, inst->generic_map, sc, &formal_scope);
    }

    void resolve_configuration(ast::configuration_declaration* config) {
        scope sc;
        sc.lib = file_lib(config->my_file);
        apply_unit_use_clauses(sc, config->packages_in_scope);
        insert_declarations(sc, config->declarative_items);
        resolve_declarations(sc, config->declarative_items);
        resolve_architecture_configuration(sc, config->block_config, config->entity_ref);
    }

    void resolve_context(ast::context_declaration* context) {
        const auto lib = file_lib(context->my_file);
        for(auto& item : context->context_items) {
            std::visit(overloaded{
                           [](ast::library_clause*) {},
                           [this, &lib](ast::use_clause* use) { resolve_use_clause(use, lib); },
                           [this, &lib](ast::context_reference* ref) { resolve_context_reference(ref, lib); },
                       },
                       item);
        }
    }

    template <typename Vector> void insert_interfaces(scope& sc, Vector& interfaces) {
        for(auto& item : interfaces)
            insert_interface(sc, item);
    }

    void insert_interface(scope& sc, ast::interface_declaration_item& item) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::interface_constant_declaration> ||
                             std::is_same_v<T, ast::interface_signal_declaration> ||
                             std::is_same_v<T, ast::interface_variable_declaration> || std::is_same_v<T, ast::interface_file_declaration>) {
                    insert(sc, node->identifier, node);
                } else if constexpr(std::is_same_v<T, ast::interface_type_declaration> ||
                                    std::is_same_v<T, ast::interface_package_declaration>) {
                    insert(sc, node->identifier, node);
                } else if constexpr(std::is_same_v<T, ast::interface_subprogram_declaration>) {
                    std::visit(
                        [this, &sc, node](auto* spec) {
                            if(spec)
                                insert(sc, spec->designator, node);
                        },
                        node->nterface_subprogram_specification);
                }
            },
            item);
    }

    template <typename Vector> void insert_declarations(scope& sc, Vector& declarations) {
        for(auto& item : declarations)
            insert_declaration(sc, item);
    }

    template <typename Variant> void insert_declaration(scope& sc, Variant& item) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::signal_declaration>) {
                    insert(sc, node->identifier, node);
                } else if constexpr(std::is_same_v<T, ast::component_declaration>) {
                    insert(sc, node->identifier, node);
                } else if constexpr(std::is_same_v<T, ast::subprogram_declaration>) {
                    auto it = sc.symbols.find(canonicalize(node->designator));
                    if(it != sc.symbols.end()) {
                        auto& res = it->second;
                        if(res.size() == 1) {
                            if(std::holds_alternative<ast::subprogram_declaration_overload*>(res[0])) {
                                std::get<ast::subprogram_declaration_overload*>(res[0])->overloads.push_back(node);
                            } else if(std::holds_alternative<ast::subprogram_declaration*>(res[0])) {
                                auto overload = elab.parser.anf.create<ast::subprogram_declaration_overload>();
                                overload->designator = node->designator;
                                overload->overloads.push_back(std::get<ast::subprogram_declaration*>(res[0]));
                                overload->overloads.push_back(node);
                                res.clear();
                                res.push_back(overload);
                            }
                            return;
                        }
                    }
                    insert(sc, node->designator, node);
                } else if constexpr(std::is_same_v<T, ast::subprogram_instantiation_declaration>) {
                    insert(sc, node->designator, node);
                } else if constexpr(std::is_same_v<T, ast::subprogram_body>) {
                    if(node->specification) {
                        auto specification = std::variant<ast::subprogram_declaration*>{node->specification};
                        insert_declaration(sc, specification);
                    }
                } else if constexpr(std::is_same_v<T, ast::package_declaration> ||
                                    std::is_same_v<T, ast::package_instantiation_declaration> || std::is_same_v<T, ast::type_declaration> ||
                                    std::is_same_v<T, ast::subtype_declaration> || std::is_same_v<T, ast::attribute_declaration> ||
                                    std::is_same_v<T, ast::group_template_declaration> || std::is_same_v<T, ast::group_declaration>) {
                    insert(sc, node->identifier, node);
                } else if constexpr(std::is_same_v<T, ast::constant_declaration> || std::is_same_v<T, ast::variable_declaration> ||
                                    std::is_same_v<T, ast::file_declaration>) {
                    insert(sc, node->identifier, node);
                } else if constexpr(std::is_same_v<T, ast::alias_declaration>) {
                    insert(sc, node->alias_designator, node);
                } else if constexpr(std::is_same_v<T, ast::configuration_specification>) {
                    sc.configuration_specs.push_back(node);
                }
            },
            item);
    }

    template <typename Vector> void resolve_interfaces(scope& sc, Vector& interfaces) {
        for(auto& item : interfaces)
            resolve_interface(sc, item);
    }

    void resolve_interface(scope& sc, ast::interface_declaration_item& item) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::interface_constant_declaration> ||
                             std::is_same_v<T, ast::interface_signal_declaration> ||
                             std::is_same_v<T, ast::interface_variable_declaration> || std::is_same_v<T, ast::interface_file_declaration>) {
                    resolve_subtype_indication(sc, node->subtype_indic);
                    sc.symbols[node->identifier].push_back(node);
                    if constexpr(!std::is_same_v<T, ast::interface_file_declaration>)
                        resolve_expression(sc, node->expression);
                } else if constexpr(std::is_same_v<T, ast::interface_subprogram_declaration>) {
                    std::visit(
                        [this, &sc](auto* spec) {
                            if(!spec)
                                return;
                            using S = std::decay_t<decltype(*spec)>;
                            if constexpr(std::is_same_v<S, ast::interface_procedure_specification>) {
                                resolve_interfaces(sc, spec->formal_parameter_list);
                            } else {
                                resolve_interfaces(sc, spec->formal_parameter_list);
                                spec->return_type_ref = lookup(sc, type_mark_text(spec->return_type_mark));
                            }
                        },
                        node->nterface_subprogram_specification);
                } else if constexpr(std::is_same_v<T, ast::interface_package_declaration>) {
                    node->package_ref = elab.find_package(sc.lib, name_text(node->name));
                    resolve_associations(sc, node->generic_map_aspect, sc, nullptr);
                }
            },
            item);
    }

    template <typename Vector> void resolve_declarations(scope& sc, Vector& declarations) {
        for(auto& item : declarations)
            resolve_declaration(sc, item);
    }

    template <typename Variant> void resolve_declaration(scope& sc, Variant& item) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::signal_declaration>) {
                    node->type_ref = lookup(sc, type_mark_text(node->type));
                    resolve_resolution(sc, node->resolution);
                    resolve_constraint(sc, node->constraint);
                    resolve_expression(sc, node->expression, base_type(sc, node->type));
                } else if constexpr(std::is_same_v<T, ast::component_declaration>) {
                    resolve_interfaces(sc, node->generic_list);
                    resolve_interfaces(sc, node->port_list);
                } else if constexpr(std::is_same_v<T, ast::configuration_specification>) {
                    resolve_component_specification(sc, node->component_spec);
                    resolve_binding(sc, node->binding, node->component_spec ? node->component_spec->component_ref : nullptr);
                } else if constexpr(std::is_same_v<T, ast::type_declaration>) {
                    resolve_type_definition(sc, node->type);
                } else if constexpr(std::is_same_v<T, ast::subtype_declaration>) {
                    resolve_subtype_indication(sc, node->indication);
                } else if constexpr(std::is_same_v<T, ast::constant_declaration>) {
                    resolve_subtype_indication(sc, node->indication);
                    resolve_expression(sc, node->expr, node->indication ? base_type(sc, node->indication->type) : std::string{});
                } else if constexpr(std::is_same_v<T, ast::variable_declaration>) {
                    resolve_subtype_indication(sc, node->indication);
                    resolve_expression(sc, node->expr, node->indication ? base_type(sc, node->indication->type) : std::string{});
                } else if constexpr(std::is_same_v<T, ast::file_declaration>) {
                    resolve_subtype_indication(sc, node->indication);
                    resolve_expression(sc, node->open_expression);
                    resolve_expression(sc, node->file_logical_name);
                } else if constexpr(std::is_same_v<T, ast::alias_declaration>) {
                    resolve_subtype_indication(sc, node->indication);
                    node->name_ref = lookup(sc, node->name);
                    node->type_mark_refs.clear();
                    node->return_type_mark_ref = {};
                    if(const auto* signature = node->signatue) {
                        for(const auto& type_mark : signature->type_marks)
                            node->type_mark_refs.push_back(lookup(sc, type_mark_text(type_mark)));
                        node->return_type_mark_ref = lookup(sc, type_mark_text(signature->return_type_mark));
                    }
                } else if constexpr(std::is_same_v<T, ast::attribute_declaration>) {
                    node->type_ref = lookup(sc, type_mark_text(node->type));
                } else if constexpr(std::is_same_v<T, ast::attribute_specification>) {
                    node->entity_refs.clear();
                    if(std::holds_alternative<ast::entity_designator_list*>(node->entity_names)) {
                        auto en = std::get<ast::entity_designator_list*>(node->entity_names);
                        for(const auto& name : en->name_list) {
                            node->entity_refs.push_back(lookup(sc, name->entity_tag));
                        }
                    } else {
                        auto en = std::get<ast::literal_node*>(node->entity_names);
                        node->entity_refs.push_back(lookup(sc, en->text));
                    }
                    resolve_expression(sc, node->expr);
                } else if constexpr(std::is_same_v<T, ast::group_declaration>) {
                    node->template_ref = lookup(sc, node->name);
                    node->constituent_refs.clear();
                    for(const auto& name : node->group_constituent_list)
                        node->constituent_refs.push_back(lookup(sc, name));
                } else if constexpr(std::is_same_v<T, ast::disconnection_specification>) {
                    node->signal_ref = lookup(sc, node->signal_name);
                    node->type_ref = lookup(sc, type_mark_text(node->type));
                    resolve_expression(sc, node->after_expression);
                } else if constexpr(std::is_same_v<T, ast::subprogram_declaration>) {
                    resolve_subprogram_declaration(sc, node);
                } else if constexpr(std::is_same_v<T, ast::subprogram_instantiation_declaration>) {
                    node->target_ref = ref_as<ast::subprogram_declaration>(lookup(sc, name_text(node->target_name)));
                } else if constexpr(std::is_same_v<T, ast::subprogram_body>) {
                    scope child{&sc};
                    child.return_type = node->specification ? node->specification->return_type : nullptr;
                    if(node->specification)
                        resolve_subprogram_declaration(child, node->specification);
                    insert_declarations(child, node->declarative_items);
                    resolve_declarations(child, node->declarative_items);
                    for(auto* stmt : node->sequential_statements)
                        resolve_sequential_statement(child, stmt);
                } else if constexpr(std::is_same_v<T, ast::package_declaration>) {
                    resolve_package(node);
                } else if constexpr(std::is_same_v<T, ast::package_instantiation_declaration>) {
                    resolve_package_instantiation(node);
                } else if constexpr(std::is_same_v<T, ast::package_body>) {
                    resolve_package_body(node);
                }
            },
            item);
    }

    void resolve_subprogram_declaration(scope& sc, ast::subprogram_declaration* subprogram) {
        if(!subprogram)
            return;
        resolve_interfaces(sc, subprogram->generic_list);
        resolve_associations(sc, subprogram->generic_map, sc, nullptr);
        resolve_interfaces(sc, subprogram->parameter_list);
        subprogram->return_type_ref = lookup(sc, type_mark_text(subprogram->return_type));
    }

    void resolve_type_definition(scope& sc, ast::type_definition_item& type) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::numeric_type_definition>) {
                    std::visit([this, &sc](auto* range) { resolve_constraint_node(sc, range); }, node->range);
                } else if constexpr(std::is_same_v<T, ast::unbounded_array_definition>) {
                    for(auto* mark : node->index_subtype_definitions)
                        resolve_type_mark(sc, mark);
                    resolve_subtype_indication(sc, node->subtype_indication_);
                } else if constexpr(std::is_same_v<T, ast::constrained_array_definition>) {
                    for(auto& constraint : node->index_constraints)
                        resolve_discrete_range(sc, constraint);
                    resolve_subtype_indication(sc, node->subtype_indication_);
                } else if constexpr(std::is_same_v<T, ast::record_type_definition>) {
                    for(auto* elem : node->element_declarations)
                        if(elem)
                            resolve_subtype_indication(sc, elem->element_subtype_definition);
                } else if constexpr(std::is_same_v<T, ast::subtype_indication>) {
                    resolve_subtype_indication(sc, node);
                } else if constexpr(std::is_same_v<T, ast::type_mark>) {
                    resolve_type_mark(sc, node);
                } else if constexpr(std::is_same_v<T, ast::literal_node>) {
                    if(!looks_like_literal(node->text))
                        node->resolved_ref = lookup(sc, node->text);
                } else if constexpr(std::is_same_v<T, ast::protected_type_definition>) {
                    resolve_declarations(sc, node->declarations);
                    resolve_declarations(sc, node->body_declarations);
                } else if constexpr(std::is_same_v<T, ast::protected_type_declaration>) {
                    resolve_declarations(sc, node->protected_type_declarative_items);
                }
            },
            type);
    }

    ast::declaration_ref lookup(scope& sc, ast::name_node* name) {
        if(!name)
            return {};
        switch(name->kind) {
        default:
            return lookup(sc, name->value);
        case ast::name_kind_e::SLICE:
            return lookup(sc, name->prefix->value);
        }
    }

    void resolve_type_mark(scope& sc, ast::type_mark* mark) {
        if(!mark)
            return;
        mark->resolved_ref = lookup(sc, mark->name);
    }

    void resolve_subtype_indication(scope& sc, ast::subtype_indication* subtype) {
        if(!subtype)
            return;
        resolve_resolution(sc, subtype->resolution);
        resolve_type_mark(sc, subtype->type);
        resolve_constraint(sc, subtype->constr);
    }

    void resolve_resolution(scope& sc, ast::resolution_indication* resolution) {
        if(!resolution)
            return;
        resolution->resolution_ref = lookup(sc, resolution->name);
        std::visit(
            [this, &sc](auto* item) {
                if constexpr(std::is_same_v<std::decay_t<decltype(item)>, ast::resolution_indication*>)
                    resolve_resolution(sc, item);
            },
            resolution->elem_resolution);
    }

    void resolve_constraint(scope& sc, ast::constraint_item& constraint) {
        std::visit([this, &sc](auto* node) { resolve_constraint_node(sc, node); }, constraint);
    }

    void resolve_constraint_node(scope& sc, ast::explicit_range* range) { resolve_range(sc, range); }
    void resolve_constraint_node(scope& sc, ast::attribute_range* range) {
        if(range) {
            range->prefix_ref = lookup(sc, range->name);
            resolve_expression(sc, range->argument);
        }
    }
    void resolve_constraint_node(scope& sc, ast::array_constraint* constraint) {
        if(!constraint)
            return;
        for(auto& item : constraint->index_constraint)
            resolve_discrete_range(sc, item);
        resolve_constraint(sc, constraint->element_constraint);
    }
    void resolve_constraint_node(scope& sc, ast::record_constraint* constraint) {
        if(!constraint)
            return;
        for(auto& elem : constraint->constraint)
            resolve_subtype_indication(sc, elem.indication);
    }

    void resolve_discrete_range(scope& sc, ast::discrete_range_item& item) {
        std::visit(
            [this, &sc](auto* node) {
                if constexpr(std::is_same_v<std::decay_t<decltype(node)>, ast::subtype_indication*>)
                    resolve_subtype_indication(sc, node);
                else
                    resolve_constraint_node(sc, node);
            },
            item);
    }

    void resolve_range(scope& sc, ast::explicit_range* range) {
        if(!range)
            return;
        resolve_expression(sc, range->left);
        resolve_expression(sc, range->right);
    }

    std::string expected_expression_type;

    std::string base_type(scope& sc, const ast::type_mark* type) {
        auto name = canonicalize(type_mark_text(type));
        auto ref = lookup(sc, name);
        while(auto* subtype = ref_as<ast::subtype_declaration>(ref)) {
            if(!subtype->indication || !subtype->indication->type)
                break;
            auto next = canonicalize(type_mark_text(subtype->indication->type));
            if(next == name)
                break;
            name = std::move(next);
            ref = lookup(sc, name);
        }
        return name;
    }

    std::string declaration_type(scope& sc, const ast::declaration_ref& ref) {
        return std::visit(
            [&](auto value) -> std::string {
                using T = std::decay_t<decltype(value)>;
                if constexpr(std::is_same_v<T, ast::subprogram_declaration*>) {
                    return value ? base_type(sc, value->return_type) : std::string();
                } else if constexpr(std::is_same_v<T, ast::variable_declaration*> || std::is_same_v<T, ast::constant_declaration*> ||
                                    std::is_same_v<T, ast::file_declaration*>) {
                    return value && value->indication ? base_type(sc, value->indication->type) : std::string();
                } else if constexpr(std::is_same_v<T, ast::element_declaration*>) {
                    return value && value->element_subtype_definition ? base_type(sc, value->element_subtype_definition->type)
                                                                      : std::string();
                } else if constexpr(std::is_same_v<T, ast::signal_declaration*>) {
                    return value ? base_type(sc, value->type) : std::string();
                } else if constexpr(std::is_same_v<T, ast::interface_constant_declaration*> ||
                                    std::is_same_v<T, ast::interface_variable_declaration*> ||
                                    std::is_same_v<T, ast::interface_signal_declaration*> ||
                                    std::is_same_v<T, ast::interface_file_declaration*>) {
                    return value && value->subtype_indic ? base_type(sc, value->subtype_indic->type) : std::string();
                }
                return {};
            },
            ref);
    }

    ast::declaration_ref parameter_ref(ast::subprogram_declaration* function, std::size_t index) {
        return std::visit([](auto* parameter) -> ast::declaration_ref { return parameter; }, function->parameter_list[index]);
    }

    bool bind_arguments(ast::name_node* call, ast::subprogram_declaration* function, std::vector<std::size_t>& indices) {
        const auto count = function->parameter_list.size();
        std::vector<bool> used(count, false);
        if(call->arguments) {
            for(auto* argument : call->arguments->associations) {
                if(!argument)
                    return false;
                auto index = indices.size();
                if(!argument->formal_name.empty()) {
                    index = count;
                    for(std::size_t i = 0; i < count; ++i) {
                        auto name = std::visit(
                            [](auto* parameter) -> std::string {
                                using T = std::decay_t<decltype(*parameter)>;
                                if constexpr(!std::is_same_v<T, ast::interface_subprogram_declaration>)
                                    return parameter ? parameter->identifier : std::string();
                                return {};
                            },
                            function->parameter_list[i]);
                        if(canonicalize(name) == canonicalize(argument->formal_name)) {
                            index = i;
                            break;
                        }
                    }
                }
                if(index >= count || used[index])
                    return false;
                used[index] = true;
                indices.push_back(index);
            }
        }
        for(std::size_t i = 0; i < count; ++i) {
            if(used[i])
                continue;
            bool has_default = std::visit(
                [](auto* parameter) {
                    using T = std::decay_t<decltype(*parameter)>;
                    if constexpr(std::is_same_v<T, ast::interface_constant_declaration> ||
                                 std::is_same_v<T, ast::interface_variable_declaration> ||
                                 std::is_same_v<T, ast::interface_signal_declaration>)
                        return std::visit([](auto* value) { return value != nullptr; }, parameter->expression);
                    return false;
                },
                function->parameter_list[i]);
            if(!has_default)
                return false;
        }
        return true;
    }

    template <typename Variant> bool matches_type(scope& sc, const Variant& expression, const std::string& expected) {
        return std::visit(
            [&](auto* node) -> bool {
                if(!node)
                    return true;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::simple_expression>) {
                    if(node->operand)
                        return matches_type(sc, ast::expression_item{node->operand}, expected);
                    if(node->lhs || node->rhs)
                        return matches_type(sc, ast::expression_item{node->lhs}, expected) &&
                               matches_type(sc, ast::expression_item{node->rhs}, expected);
                    return matches_type(sc, node->first_primary, expected);
                } else if constexpr(std::is_same_v<T, ast::qualified_expression>) {
                    return expected.empty() || base_type(sc, node->type) == expected;
                } else if constexpr(std::is_same_v<T, ast::name_node> || std::is_same_v<T, ast::literal_node>) {
                    const auto text = [&]() -> std::string {
                        if constexpr(std::is_same_v<T, ast::name_node>)
                            return name_text(node);
                        else
                            return node->text;
                    }();
                    auto ref = lookup(sc, text);
                    if constexpr(std::is_same_v<T, ast::name_node>) {
                        if(ref_as<ast::subprogram_declaration_overload>(ref) || ref_as<ast::subprogram_declaration>(ref))
                            return select_function(sc, node, ref, expected) != nullptr;
                    }
                    if(expected.empty())
                        return true;
                    auto type = declaration_type(sc, ref);
                    if(!type.empty())
                        return type == expected;
                    auto literal = canonicalize(text);
                    if(literal == "true" || literal == "false")
                        return expected == "boolean";
                    if(!literal.empty() && std::isdigit(static_cast<unsigned char>(literal.front())))
                        return literal.find('.') == std::string::npos ? expected == "integer" : expected == "real";
                    // Character and string literals are interpreted in the expected type.
                    return true;
                }
                return true;
            },
            expression);
    }

    ast::subprogram_declaration* select_function(scope& sc, ast::name_node* call, const ast::declaration_ref& ref,
                                                 const std::string& expected) {
        ast::subprogram_declaration* selected = nullptr;
        bool ambiguous = false;
        auto consider = [&](ast::subprogram_declaration* function) {
            if(!function || !function->is_function || (!expected.empty() && base_type(sc, function->return_type) != expected))
                return;
            std::vector<std::size_t> indices;
            if(!bind_arguments(call, function, indices))
                return;
            for(std::size_t i = 0; i < indices.size(); ++i) {
                auto* actual = call->arguments->associations[i]->act_designator;
                if(!actual || !matches_type(sc, actual->expr, declaration_type(sc, parameter_ref(function, indices[i]))))
                    return;
            }
            if(selected && selected != function)
                ambiguous = true;
            selected = function;
        };
        if(auto* overload = ref_as<ast::subprogram_declaration_overload>(ref)) {
            for(auto* function : overload->overloads)
                consider(function);
        } else {
            consider(ref_as<ast::subprogram_declaration>(ref));
        }
        return ambiguous ? nullptr : selected;
    }

    void resolve_expression(scope& sc, ast::expression_item& expression, std::string expected = {}) {
        auto previous = std::move(expected_expression_type);
        expected_expression_type = std::move(expected);
        std::visit(
            [this, &sc](auto* node) {
                if(node)
                    resolve_expression_node(sc, node);
            },
            expression);
        expected_expression_type = std::move(previous);
    }

    void resolve_enum(scope& sc, std::string const& enum_name, ast::expression_item& expression) {
        if(!std::visit([](auto* node) { return node != nullptr; }, expression))
            return;
        scope severity_scope{&sc};
        auto* severity_type = ref_as<ast::type_declaration>(lookup(sc, enum_name));
        if(severity_type) {
            auto* enumeration = std::get_if<ast::enumeration_type_definition*>(&severity_type->type);
            if(enumeration && *enumeration)
                for(const auto& literal : (*enumeration)->enumeration_literals)
                    insert(severity_scope, literal->literal, literal);
        }
        resolve_expression(severity_scope, expression);
    }

    void resolve_primary(scope& sc, ast::primary_item& primary) {
        std::visit(
            [this, &sc](auto* node) {
                if(node)
                    resolve_expression_node(sc, node);
            },
            primary);
    }

    void resolve_expression_node(scope& sc, ast::literal_node* node) {
        if(!node || looks_like_literal(node->text))
            return;
        node->resolved_ref = lookup(sc, node->text);
    }
    void resolve_expression_node(scope& sc, ast::name_node* node) {
        auto name = name_text(node);
        if(!node || name.empty())
            return;
        if(!node->arguments && (name.at(0) == '"' || name.at(0) == '\'')) // name is a character or a string
            return;
        node->resolved_ref = lookup(sc, name);
        if(auto* function = select_function(sc, node, node->resolved_ref, expected_expression_type)) {
            node->resolved_ref = function;
            std::vector<std::size_t> indices;
            bind_arguments(node, function, indices);
            for(std::size_t i = 0; i < indices.size(); ++i) {
                auto* argument = node->arguments->associations[i];
                argument->formal_ref = parameter_ref(function, indices[i]);
                if(argument->act_designator)
                    resolve_expression(sc, argument->act_designator->expr, declaration_type(sc, argument->formal_ref));
            }
            return;
        }
        if(node->attribute)
            resolve_expression(sc, node->attribute->argument);
        if(node->slice)
            resolve_range(sc, node->slice->range);
        if(node->arguments)
            resolve_associations(sc, node->arguments->associations, sc, nullptr);
    }
    void resolve_expression_node(scope& sc, ast::allocator* node) {
        if(!node)
            return;
        resolve_subtype_indication(sc, node->si);
        resolve_expression_node(sc, node->qe);
    }
    void resolve_expression_node(scope& sc, ast::aggregate* node) {
        if(!node)
            return;
        scope choices{&sc};
        auto* type = ref_as<ast::type_declaration>(lookup(sc, expected_expression_type));
        auto* record = type ? std::get_if<ast::record_type_definition*>(&type->type) : nullptr;
        if(record && *record)
            for(auto* element : (*record)->element_declarations)
                insert(choices, element->identifier, element);
        for(auto* assoc : node->elem_assoc) {
            if(!assoc)
                continue;
            for(auto& choice : assoc->choices)
                resolve_choice(choices, choice);
            resolve_expression(sc, assoc->expr);
        }
    }
    void resolve_expression_node(scope& sc, ast::qualified_expression* node) {
        if(!node)
            return;
        node->type_ref = lookup(sc, node->type->name->value);
        auto previous = std::move(expected_expression_type);
        expected_expression_type = base_type(sc, node->type);
        resolve_expression_node(sc, node->aggr);
        expected_expression_type = std::move(previous);
    }
    void resolve_expression_node(scope& sc, ast::simple_expression* node) {
        if(!node)
            return;
        resolve_primary(sc, node->first_primary);
        resolve_primary(sc, node->secondary_primary);
        resolve_expression_node(sc, node->lhs);
        resolve_expression_node(sc, node->rhs);
        resolve_expression_node(sc, node->operand);
    }
    void resolve_expression_node(scope& sc, ast::conditional_primary* node) {
        if(node)
            resolve_primary(sc, node->prim);
    }
    void resolve_expression_node(scope& sc, ast::binary_expression* node) {
        if(!node)
            return;
        resolve_expression(sc, node->lhs);
        resolve_expression(sc, node->rhs);
    }

    void resolve_target(scope& sc, ast::target_item& target) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::aggregate>)
                    resolve_expression_node(sc, node);
                else if constexpr(std::is_same_v<T, ast::name_node>)
                    resolve_expression_node(sc, node);
            },
            target);
    }

    void resolve_associations(scope& current_scope, std::vector<ast::association_element*>& associations, scope& actual_scope,
                              scope* formal_scope) {
        for(auto* assoc : associations) {
            if(!assoc)
                continue;
            if(formal_scope && !assoc->formal_name.empty())
                assoc->formal_ref = lookup(*formal_scope, assoc->formal_name);
            if(!assoc->actual_name.empty())
                assoc->actual_ref = lookup(actual_scope, assoc->actual_name);
            if(assoc->act_designator) {
                resolve_expression(current_scope, assoc->act_designator->expr);
                resolve_subtype_indication(current_scope, assoc->act_designator->indication);
            }
        }
    }

    scope make_interface_scope(const std::string& lib, ast::entity_declaration* entity, ast::component_declaration* component) {
        scope formal;
        formal.lib = lib;
        if(entity) {
            insert_interfaces(formal, entity->generic_list);
            insert_interfaces(formal, entity->port_list);
        }
        if(component) {
            insert_interfaces(formal, component->generic_list);
            insert_interfaces(formal, component->port_list);
        }
        return formal;
    }

    void resolve_component_specification(scope& sc, ast::component_specification* spec) {
        if(!spec)
            return;
        spec->component_ref = ref_as<ast::component_declaration>(lookup(sc, spec->name));
    }

    void resolve_binding(scope& sc, ast::binding_indication* binding, ast::component_declaration* component = nullptr) {
        if(!binding || binding->type == ast::entity_aspect_e::OPEN)
            return;

        scope actual{&sc};
        if(component) {
            insert_interfaces(actual, component->generic_list);
            insert_interfaces(actual, component->port_list);
        }
        if(binding->type == ast::entity_aspect_e::ENTITY) {
            binding->entity_ref = elab.find_entity(sc.lib, binding->unit_ref);
            binding->architecture_ref = elab.find_architecture(sc.lib, binding->unit_ref, binding->identifier);
            scope formal = make_interface_scope(sc.lib, binding->entity_ref, nullptr);
            resolve_associations(actual, binding->generic_map, actual, &formal);
            resolve_associations(actual, binding->port_map, actual, &formal);
        } else if(binding->type == ast::entity_aspect_e::CONFIGURATION) {
            binding->configuration_ref = elab.find_configuration(sc.lib, binding->unit_ref);
            if(binding->configuration_ref)
                binding->entity_ref = binding->configuration_ref->entity_ref;
            scope formal = make_interface_scope(sc.lib, binding->entity_ref, nullptr);
            resolve_associations(actual, binding->generic_map, actual, &formal);
            resolve_associations(actual, binding->port_map, actual, &formal);
        }
    }

    ast::configuration_specification* find_matching_configuration(scope& sc, const std::string& label, const std::string& component_name) {
        const auto label_key = canonicalize(label);
        auto* component = ref_as<ast::component_declaration>(lookup(sc, component_name));
        for(scope* current = &sc; current; current = current->parent) {
            ast::configuration_specification* others = nullptr;
            for(auto* config : current->configuration_specs) {
                if(!config || !config->component_spec)
                    continue;
                if(!component || config->component_spec->component_ref != component)
                    continue;
                for(const auto& instantiation : config->component_spec->instantiations) {
                    const auto inst_key = canonicalize(instantiation);
                    if(inst_key == label_key || is_all_name(inst_key))
                        return config;
                    if(is_others_name(inst_key))
                        others = config;
                }
            }
            if(others)
                return others;
        }
        return nullptr;
    }

    void resolve_component_instantiation(scope& sc, const std::string& label, ast::component_instantiation_statement* inst) {
        if(!inst)
            return;

        inst->binding_ref = nullptr;
        inst->component_ref = nullptr;
        inst->entity_ref = nullptr;
        inst->architecture_ref = nullptr;
        inst->configuration_ref = nullptr;
        if(inst->unit_kind == ast::instantiated_unit_kind_e::ENTITY) {
            inst->entity_ref = elab.find_entity(sc.lib, inst->unit_name);
            inst->architecture_ref = elab.find_architecture(sc.lib, inst->unit_name, inst->architecture_id);
        } else if(inst->unit_kind == ast::instantiated_unit_kind_e::CONFIGURATION) {
            inst->configuration_ref = elab.find_configuration(sc.lib, inst->unit_name);
            if(inst->configuration_ref)
                inst->entity_ref = inst->configuration_ref->entity_ref;
        } else {
            inst->component_ref = ref_as<ast::component_declaration>(lookup(sc, inst->unit_name));
            if(auto* config = find_matching_configuration(sc, label, inst->unit_name)) {
                inst->binding_ref = config->binding;
                resolve_binding(sc, config->binding, inst->component_ref);
                if(config->binding) {
                    inst->entity_ref = config->binding->entity_ref;
                    inst->architecture_ref = config->binding->architecture_ref;
                    inst->configuration_ref = config->binding->configuration_ref;
                }
            }
            // Default bindings are supplied by the linker after reference resolution.
        }

        if(inst->configuration_ref && !inst->entity_ref)
            inst->entity_ref = inst->configuration_ref->entity_ref;
        if(inst->entity_ref)
            elab.instantiated_entities.insert(inst->entity_ref);

        scope formal = make_interface_scope(sc.lib, inst->entity_ref, inst->component_ref);
        resolve_associations(sc, inst->generic_map, sc, &formal);
        resolve_associations(sc, inst->port_map, sc, &formal);
    }

    void resolve_architecture_configuration(scope& config_scope, ast::block_configuration* block, ast::entity_declaration* entity) {
        if(!block || !block->block_spec || !entity)
            return;
        auto* arch = elab.find_architecture(file_lib(entity->my_file), entity->identifier, block->block_spec->label);
        if(!arch)
            return;

        scope entity_scope{&config_scope};
        entity_scope.lib = file_lib(entity->my_file);
        apply_unit_use_clauses(entity_scope, entity->packages_in_scope);
        insert_interfaces(entity_scope, entity->generic_list);
        insert_interfaces(entity_scope, entity->port_list);
        insert_declarations(entity_scope, entity->entity_declarative_items);
        scope arch_scope{&entity_scope};
        apply_unit_use_clauses(arch_scope, arch->packages_in_scope);
        insert_declarations(arch_scope, arch->block_declarative_items);
        resolve_block_configuration(arch_scope, block, arch->concurrent_statements, config_scope);
    }

    void resolve_nested_block_configuration(scope& sc, ast::block_configuration* block,
                                            const std::vector<ast::concurrent_statement*>& statements, scope& config_scope) {
        if(!block || !block->block_spec)
            return;
        const auto label = canonicalize(block->block_spec->label);
        for(auto* stmt : statements) {
            if(!stmt || canonicalize(stmt->label) != label)
                continue;
            bool found = false;
            std::visit(
                [this, &sc, block, &config_scope, &found](auto* node) {
                    if(!node)
                        return;
                    using T = std::decay_t<decltype(*node)>;
                    scope child{&sc};
                    if constexpr(std::is_same_v<T, ast::block_statement>) {
                        insert_interfaces(child, node->generic_list);
                        insert_interfaces(child, node->port_list);
                        insert_declarations(child, node->block_declarative_items);
                        resolve_block_configuration(child, block, node->concurrent_statements, config_scope);
                        found = true;
                    } else if constexpr(std::is_same_v<T, ast::for_generate_statement>) {
                        insert_declarations(child, node->body.block_declarative_items);
                        resolve_block_configuration(child, block, node->body.concurrent_statements, config_scope);
                        found = true;
                    }
                },
                stmt->statement);
            if(found)
                return;
        }
        elab.add_diagnostic(ast::error_data::error_kind_t::ELABORATIONERROR,
                            "cannot resolve configuration block: " + block->block_spec->label);
    }

    void resolve_block_configuration(scope& sc, ast::block_configuration* block, const std::vector<ast::concurrent_statement*>& statements,
                                     scope& config_scope) {
        if(!block)
            return;
        scope child{&sc};
        child.use_clauses = block->use_clauses;
        if(block->block_spec)
            resolve_generate_specification(child, block->block_spec->generate_specification);
        for(auto* use : child.use_clauses)
            resolve_use_clause(use, child.lib);
        for(auto& item : block->configuration_items) {
            std::visit(
                [this, &child, &statements, &config_scope](auto* node) {
                    if(!node)
                        return;
                    using T = std::decay_t<decltype(*node)>;
                    if constexpr(std::is_same_v<T, ast::block_configuration>) {
                        resolve_nested_block_configuration(child, node, statements, config_scope);
                    } else if constexpr(std::is_same_v<T, ast::component_configuration>) {
                        resolve_component_specification(child, node->component_spec);
                        resolve_binding(child, node->binding, node->component_spec ? node->component_spec->component_ref : nullptr);
                        if(node->block_config) {
                            // A component's nested block configures the bound entity,
                            // not a block in the enclosing architecture.
                            auto* entity = node->binding ? node->binding->entity_ref : nullptr;
                            if(!node->binding && node->component_spec && node->component_spec->component_ref)
                                entity = elab.find_entity(child.lib, node->component_spec->component_ref->identifier);
                            resolve_architecture_configuration(config_scope, node->block_config, entity);
                        }
                    }
                },
                item);
        }
    }

    void resolve_entity_statement(scope& sc, ast::entity_statement* stmt) {
        if(!stmt)
            return;
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::process_statement>)
                    resolve_process(sc, node);
                else if constexpr(std::is_same_v<T, ast::concurrent_procedure_call_statement>)
                    node->procedure_ref = lookup(sc, node->name);
                else if constexpr(std::is_same_v<T, ast::concurrent_assertion_statement>) {
                    resolve_expression(sc, node->condition);
                    resolve_expression(sc, node->report);
                    resolve_expression(sc, node->severity);
                }
            },
            stmt->statement);
    }

    void resolve_concurrent_statement(scope& sc, ast::concurrent_statement* stmt) {
        if(!stmt)
            return;
        std::visit(
            [this, &sc, stmt](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::component_instantiation_statement>) {
                    const auto label = stmt->label.empty() ? node->label : stmt->label;
                    resolve_component_instantiation(sc, label, node);
                } else if constexpr(std::is_same_v<T, ast::block_statement>) {
                    resolve_block_statement(sc, node);
                } else if constexpr(std::is_same_v<T, ast::for_generate_statement>) {
                    resolve_generate_body(sc, node->body);
                } else if constexpr(std::is_same_v<T, ast::if_generate_statement>) {
                    for(auto* clause : node->clauses) {
                        if(!clause)
                            continue;
                        resolve_expression(sc, clause->condition);
                        resolve_generate_body(sc, clause->body);
                    }
                    resolve_generate_body(sc, node->else_body);
                } else if constexpr(std::is_same_v<T, ast::case_generate_statement>) {
                    for(auto* alt : node->alternatives)
                        if(alt)
                            resolve_generate_body(sc, alt->body);
                } else if constexpr(std::is_same_v<T, ast::process_statement>) {
                    resolve_process(sc, node);
                } else if constexpr(std::is_same_v<T, ast::concurrent_procedure_call_statement>) {
                    node->procedure_ref = lookup(sc, node->name);
                } else if constexpr(std::is_same_v<T, ast::concurrent_assertion_statement>) {
                    resolve_expression(sc, node->condition);
                    resolve_expression(sc, node->report);
                    resolve_expression(sc, node->severity);
                } else if constexpr(std::is_same_v<T, ast::concurrent_signal_assignment_any>) {
                    resolve_target(sc, node->target);
                    resolve_expression(sc, node->delay_mechanism_reject);
                    for(auto* waveform : node->waveform)
                        resolve_waveform(sc, waveform);
                    for(auto* conditional : node->conditional_waveforms) {
                        if(!conditional)
                            continue;
                        for(auto* waveform : conditional->waveform)
                            resolve_waveform(sc, waveform);
                        resolve_expression(sc, conditional->condition);
                    }
                } else if constexpr(std::is_same_v<T, ast::concurrent_selected_signal_assignment>) {
                    resolve_expression(sc, node->with_expression);
                    resolve_target(sc, node->target);
                    resolve_expression(sc, node->delay_mechanism_reject);
                    for(auto* selected : node->selected_waveforms)
                        resolve_selected_waveform(sc, selected);
                }
            },
            stmt->statement);
    }

    void resolve_block_statement(scope& parent, ast::block_statement* block) {
        if(!block)
            return;
        scope sc{&parent};
        resolve_expression(parent, block->condition);
        insert_interfaces(sc, block->generic_list);
        insert_interfaces(sc, block->port_list);
        insert_declarations(sc, block->block_declarative_items);
        resolve_interfaces(sc, block->generic_list);
        resolve_interfaces(sc, block->port_list);
        resolve_associations(sc, block->generic_map, parent, &sc);
        resolve_associations(sc, block->port_map, parent, &sc);
        resolve_declarations(sc, block->block_declarative_items);
        for(auto* stmt : block->concurrent_statements)
            resolve_concurrent_statement(sc, stmt);
    }

    void resolve_generate_body(scope& parent, ast::generate_statement_body& body) {
        scope sc{&parent};
        insert_declarations(sc, body.block_declarative_items);
        resolve_declarations(sc, body.block_declarative_items);
        for(auto* stmt : body.concurrent_statements)
            resolve_concurrent_statement(sc, stmt);
    }

    void resolve_process(scope& parent, ast::process_statement* process) {
        if(!process)
            return;
        scope sc{&parent};
        process->sensitivity_refs.clear();
        for(const auto& name : process->sensitivity_list)
            process->sensitivity_refs.push_back(lookup(parent, name));
        insert_declarations(sc, process->declarative_items);
        resolve_declarations(sc, process->declarative_items);
        for(auto* stmt : process->sequential_statements)
            resolve_sequential_statement(sc, stmt);
    }

    void resolve_waveform(scope& sc, ast::waveform_element* waveform) {
        if(!waveform)
            return;
        resolve_expression(sc, waveform->value);
        resolve_expression(sc, waveform->after_expression);
    }

    void resolve_selected_waveform(scope& sc, ast::selected_waveform_element* selected) {
        if(!selected)
            return;
        for(auto* waveform : selected->waveform)
            resolve_waveform(sc, waveform);
        for(auto& choice : selected->choices)
            resolve_choice(sc, choice);
    }

    void resolve_choice(scope& sc, ast::choice_item& choice) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::subtype_indication>)
                    resolve_subtype_indication(sc, node);
                else if constexpr(std::is_same_v<T, ast::attribute_range> || std::is_same_v<T, ast::explicit_range>)
                    resolve_constraint_node(sc, node);
                else if constexpr(std::is_same_v<T, ast::simple_expression>)
                    resolve_expression_node(sc, node);
                else if constexpr(std::is_same_v<T, ast::literal_node>)
                    resolve_expression_node(sc, node);
            },
            choice);
    }

    void resolve_sequential_statement(scope& sc, ast::sequential_statement* stmt) {
        if(!stmt)
            return;
        resolve_sequential_item(sc, stmt->stmt);
    }

    void resolve_sequential_item(scope& sc, ast::sequential_statement_item& item) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::wait_statement>) {
                    node->sensitivity_refs.clear();
                    for(const auto& name : node->sensitivity_list)
                        node->sensitivity_refs.push_back(lookup(sc, name));
                    resolve_expression(sc, node->condition_clause);
                    resolve_expression(sc, node->timeout_clause);
                } else if constexpr(std::is_same_v<T, ast::assertion_statement>) {
                    resolve_expression(sc, node->condition);
                    resolve_expression(sc, node->report);
                    resolve_enum(sc, "severity_level", node->severity);
                } else if constexpr(std::is_same_v<T, ast::report_statement>) {
                    resolve_expression(sc, node->report);
                    resolve_enum(sc, "severity_level", node->severity);
                } else if constexpr(std::is_same_v<T, ast::simple_waveform_assignment>) {
                    resolve_target(sc, node->target);
                    resolve_expression(sc, node->delay_mechanism_reject);
                    for(auto& waveform : node->waveform)
                        resolve_waveform_value(sc, waveform);
                } else if constexpr(std::is_same_v<T, ast::simple_force_assignment>) {
                    resolve_target(sc, node->target);
                    for(auto& waveform : node->waveform)
                        resolve_waveform_value(sc, waveform);
                } else if constexpr(std::is_same_v<T, ast::simple_release_assignment>) {
                    resolve_target(sc, node->target);
                } else if constexpr(std::is_same_v<T, ast::conditional_waveform_assignment>) {
                    resolve_target(sc, node->target);
                    resolve_expression(sc, node->delay_mechanism_reject);
                    for(auto& conditional : node->conditional_waveforms)
                        resolve_conditional_waveform_value(sc, conditional);
                } else if constexpr(std::is_same_v<T, ast::conditional_force_assignment>) {
                    resolve_target(sc, node->target);
                    for(auto* conditional : node->conditional_expressions)
                        resolve_conditional_expression(sc, conditional);
                } else if constexpr(std::is_same_v<T, ast::selected_waveform_assignment>) {
                    resolve_expression(sc, node->with_expression);
                    resolve_target(sc, node->target);
                    resolve_expression(sc, node->delay_mechanism_reject);
                    for(auto* selected : node->selected_waveforms)
                        resolve_selected_waveform(sc, selected);
                } else if constexpr(std::is_same_v<T, ast::selected_force_assignment>) {
                    resolve_expression(sc, node->with_expression);
                    resolve_target(sc, node->target);
                    for(auto* selected : node->selected_expressions)
                        resolve_selected_expression(sc, selected);
                } else if constexpr(std::is_same_v<T, ast::simple_variable_assignment>) {
                    resolve_target(sc, node->target);
                    auto type = std::visit(
                        [&](auto* target) -> std::string {
                            using Target = std::decay_t<decltype(*target)>;
                            if constexpr(std::is_same_v<Target, ast::name_node>)
                                return target ? declaration_type(sc, target->resolved_ref) : std::string();
                            return {};
                        },
                        node->target);
                    resolve_expression(sc, node->value, std::move(type));
                } else if constexpr(std::is_same_v<T, ast::conditional_variable_assignment>) {
                    resolve_target(sc, node->target);
                    for(auto* conditional : node->conditional_expressions)
                        resolve_conditional_expression(sc, conditional);
                } else if constexpr(std::is_same_v<T, ast::selected_variable_assignment>) {
                    resolve_expression(sc, node->with_expression);
                    resolve_target(sc, node->target);
                    for(auto* selected : node->selected_expressions)
                        resolve_selected_expression(sc, selected);
                } else if constexpr(std::is_same_v<T, ast::procedure_call_statement>) {
                    node->procedure_ref = lookup(sc, node->name);
                } else if constexpr(std::is_same_v<T, ast::if_statement>) {
                    for(auto& clause : node->if_clauses) {
                        resolve_expression(sc, std::get<0>(clause));
                        for(auto& nested : std::get<1>(clause))
                            resolve_sequential_item(sc, nested);
                    }
                    for(auto& nested : node->else_clauses)
                        resolve_sequential_item(sc, nested);
                } else if constexpr(std::is_same_v<T, ast::case_statement>) {
                    resolve_expression(sc, node->expression);
                    for(auto& alt : node->alternatives) {
                        for(auto& choice : alt.choices)
                            resolve_choice(sc, choice);
                        for(auto& nested : alt.statements)
                            resolve_sequential_item(sc, nested);
                    }
                } else if constexpr(std::is_same_v<T, ast::loop_statement>) {
                    std::visit(
                        [this, &sc](auto* iteration) {
                            if(!iteration)
                                return;
                            using I = std::decay_t<decltype(*iteration)>;
                            if constexpr(std::is_same_v<I, ast::parameter_specification>)
                                resolve_discrete_range(sc, iteration->range);
                            else
                                resolve_expression_node(sc, iteration);
                        },
                        node->iteration_scheme);
                    for(auto& nested : node->statements)
                        resolve_sequential_item(sc, nested);
                } else if constexpr(std::is_same_v<T, ast::next_statement>) {
                    resolve_expression(sc, node->exit_expression);
                } else if constexpr(std::is_same_v<T, ast::exit_statement>) {
                    resolve_expression(sc, node->exit_expression);
                } else if constexpr(std::is_same_v<T, ast::return_statement>) {
                    resolve_expression(sc, node->return_expression, base_type(sc, sc.return_type));
                }
            },
            item);
    }

    void resolve_generate_specification(scope& sc, ast::generate_specification_item& item) {
        std::visit(
            [this, &sc](auto* node) {
                if(!node)
                    return;
                using T = std::decay_t<decltype(*node)>;
                if constexpr(std::is_same_v<T, ast::subtype_indication>)
                    resolve_subtype_indication(sc, node);
                else if constexpr(std::is_same_v<T, ast::attribute_range> || std::is_same_v<T, ast::explicit_range>)
                    resolve_constraint_node(sc, node);
                else
                    resolve_expression_node(sc, node);
            },
            item);
    }

    void resolve_waveform_value(scope& sc, ast::waveform_element& waveform) {
        resolve_expression(sc, waveform.value);
        resolve_expression(sc, waveform.after_expression);
    }

    void resolve_conditional_waveform_value(scope& sc, ast::conditional_waveform_element& conditional) {
        for(auto* waveform : conditional.waveform)
            resolve_waveform(sc, waveform);
        resolve_expression(sc, conditional.condition);
    }

    void resolve_conditional_expression(scope& sc, ast::conditional_expression_element* conditional) {
        if(!conditional)
            return;
        resolve_expression(sc, conditional->value);
        resolve_expression(sc, conditional->condition);
    }

    void resolve_selected_expression(scope& sc, ast::selected_expression_element* selected) {
        if(!selected)
            return;
        resolve_waveform_value(sc, selected->waveform);
        for(auto& choice : selected->choices)
            resolve_choice(sc, choice);
    }
};

} // namespace vhdl_fe
