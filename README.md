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
