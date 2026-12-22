# Legal VHDL fragments

These legacy snippets were previously classified as invalid/unsupported. `wait`,
delayed signal assignment, and real types are legal VHDL-2008 constructs in the
appropriate context. These files are fragments, not complete design files.

The M0/M1 catalog tests complete wrappers as `S01-legacy-wait`,
`S02-legacy-after`, and `D09-legacy-real`. Their semantic and synthesis
restrictions are separate from parser acceptance.
