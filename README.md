[![CMake Build  & Test](https://github.com/HYPRSENSE-Project/VHDL-Frontend/actions/workflows/cmake-single-platform.yml/badge.svg)](https://github.com/HYPRSENSE-Project/VHDL-Frontend/actions/workflows/cmake-single-platform.yml)

# VHDL-Frontend

The current state uses the grammar from [hdlConvertor](https://github.com/Nic30/hdlConvertor.git).
The parser is a complete reimplementation with the goal to create an elaborated versions of the primary unit(s).
The AST can be found [src/ast/ast_nodes.h](https://github.com/HYPRSENSE-Project/VHDL-Frontend/blob/feature/standalone_parser/src/ast/ast_nodes.h).
It holds the parsed elements as well as the resolved references after elaboration.

## Embedded VHDL packages

The build embeds every `.vhdl` file under `contrib` into the
`vhdl_fe::embedded_vhdl` static library. The parser links this library publicly,
so applications and tests linking `vhdl_fe::parser` can use it directly:

```cpp
#include <embedded_vhdl.h>
#include <parser.h>
#include <sstream>
#include <string>

auto source = embedded_vhdl::get("ieee/std_logic_1164.vhdl");
std::istringstream stream{std::string(source)};

parser::parser parser;
auto* package = parser.parse_str(std::string(source), parser::encoding::UTF_8,
                                 "ieee", "ieee/std_logic_1164.vhdl");
```

Resource names use `/` separators and are relative to `contrib`. `get()` returns
a `std::string_view` with static lifetime and throws `std::out_of_range` for an
unknown name. Strings and stringstreams can be constructed from the view as
shown above. The contents retain their original bytes and encoding. The optional
fourth argument of `parse_str()` supplies a filename for source locations and
diagnostics; it defaults to `<string>`. Use `parser::encoding::ISO_8859_1` when
parsing `ieee/numeric_bit.vhdl` or `ieee/numeric_std.vhdl`, which contain Latin-1
comments.

CMake runs `scripts/embed_vhdl.py` to generate a single C++ source file in the
build directory, and regenerates it when the inputs change. No package files
are needed at runtime, and packages are parsed only when requested by the caller.
The embedded sources retain their copyright notices; see `contrib/LICENSE` for
their license.

## Configuration binding

Register the design files before resolving references. Select a top-level
configuration explicitly; loading its declaration alone does not activate it:

```cpp
vhdl_fe::elaborator elab(parser);
elab.add_design_files(files);
elab.resolve_references("top_config", "work"); // Also accepts "library.top_config".
auto const& roots = elab.get_elaborated_top_modules();
```

Without a configuration argument, roots use the existing top-entity discovery
and default architecture selection. `get_top_modules()` returns source entities;
`get_elaborated_top_modules()` returns the effective instance hierarchy. Each
node holds its label, source statement, binding, and children. The binding's
`entity_ref`, `architecture_ref`, and `configuration_ref` describe that instance;
`binding_ref` retains its binding indication and generic/port maps. An open
binding has `is_open` set and no bound entity or children. Block and generate
scopes also appear as hierarchy nodes, with no entity binding.

Configuration declarations apply recursively to selected instances, including
named, `all`, and `others` selectors. Effective bindings do not overwrite shared
architecture ASTs, so two instances can use different configurations. Use
`validate_elaborated_hierarchy(roots)` to check effective bindings;
`validate_resolved_ast(files)` checks the source AST and its default/local
bindings. The hierarchy remains structural: generate conditions, iteration
indices and generic values are not evaluated or unrolled. Recursive architecture expansion is
diagnosed rather than expanded indefinitely. Hierarchy references remain valid
until the next `resolve_references()` call; source AST pointers are parser-owned.

## Parser test plan

The [IEEE 1076-2008 parser test plan](docs/vhdl-2008-parser-test-plan.md)
defines clause coverage, prioritized test families, AST and diagnostic checks,
and conformance criteria. It also records current test coverage and implementation
risks.

M0, M1, and M2 are implemented in a phase-aware Catch2 suite. See
[running and extending the parser tests](docs/vhdl-2008-parser-testing.md) for
commands, fixture metadata, coverage accounting, and remaining milestones.
M2 adds configuration, generic contract, composite constraint, protected type,
external name, generate body, and attribute coverage, plus an alternative-level
grammar ledger. The lexer recognizes all 115 VHDL-2008 reserved words; full embedded PSL syntax
and tool directives remain later-milestone work.
