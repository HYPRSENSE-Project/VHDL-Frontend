// SPDX-License-Identifier: MIT
// Copyright (c) 2026 MINRES Technologies GmbH

#pragma once

#include <ast_nodes.h>
#include <error_data.h>
#include <vector>

namespace vhdl_fe {

struct elaborated_instance;

std::vector<ast::error_data> validate_resolved_ast(const std::vector<ast::design_file*>& design_files);
// Validate effective instance bindings; source AST bindings may differ when a
// configuration declaration is selected.
std::vector<ast::error_data> validate_elaborated_hierarchy(const std::vector<elaborated_instance>& roots);

} // namespace vhdl_fe
