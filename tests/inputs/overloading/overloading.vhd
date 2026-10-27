-- Self-contained VHDL-93 example of overloaded functions.
-- Run from a temporary directory to keep GHDL artifacts out of the source tree:
--   ghdl -a --std=93 /absolute/path/to/overloading.vhd
--   ghdl -e --std=93 overloading_tb
--   ghdl -r --std=93 overloading_tb --assert-level=error
-- A successful run reports "All overloaded function checks passed".

package overloading_pkg is
    -- Same name and parameter count, different parameter types.
    function combine(left, right : integer) return integer;
    function combine(left, right : boolean) return boolean;
    function combine(left, right : bit_vector) return bit_vector;

    -- Same name, different parameter count.
    function combine(left, middle, right : integer) return integer;

    -- Same name and parameter types, different return types. The caller's
    -- expected result type selects the function.
    function decode(value : bit) return integer;
    function decode(value : bit) return boolean;

    type point is record
        x : integer;
        y : integer;
    end record;

    -- Operator symbols can also name overloaded functions.
    function "+"(left, right : point) return point;
end package overloading_pkg;

package body overloading_pkg is
    function combine(left, right : integer) return integer is
    begin
        return left + right;
    end function combine;

    function combine(left, right : boolean) return boolean is
    begin
        return left or right;
    end function combine;

    function combine(left, right : bit_vector) return bit_vector is
    begin
        return left & right;
    end function combine;

    function combine(left, middle, right : integer) return integer is
    begin
        -- Calls the two-parameter integer overload twice.
        return combine(combine(left, middle), right);
    end function combine;

    function decode(value : bit) return integer is
    begin
        if value = '1' then
            return 1;
        end if;
        return 0;
    end function decode;

    function decode(value : bit) return boolean is
    begin
        return value = '1';
    end function decode;

    function "+"(left, right : point) return point is
    begin
        return (x => left.x + right.x, y => left.y + right.y);
    end function "+";
end package body overloading_pkg;

use work.overloading_pkg.all;

entity overloading_tb is
end entity overloading_tb;

architecture sim of overloading_tb is
begin
    checks : process
        variable sum : integer;
        variable flag : boolean;
        variable bits : bit_vector(3 downto 0);
        variable a : point := (x => 2, y => -3);
        variable b : point := (x => 5, y => 4);
        variable result_point : point;
    begin
        -- Positional association: argument types select the overload.
        sum := combine(2, 3);
        assert sum = 5 report "integer overload failed" severity failure;
        assert combine(-4, 4) = 0
            report "integer overload with negative input failed" severity failure;

        flag := combine(false, true);
        assert flag report "boolean overload failed" severity failure;
        assert not combine(false, false)
            report "boolean overload with false inputs failed" severity failure;

        -- Qualification explicitly types literals that could otherwise match
        -- other array types. The returned vector is unconstrained.
        bits := combine(bit_vector'("10"), bit_vector'("01"));
        assert bits = "1001" report "vector overload failed" severity failure;

        -- Arity distinguishes the three-parameter overload.
        sum := combine(2, 3, 4);
        assert sum = 9 report "three-parameter overload failed" severity failure;

        -- Named association may reorder arguments; resolution still uses types.
        sum := combine(right => 7, left => 5);
        assert sum = 12 report "named integer call failed" severity failure;
        bits := combine(right => bit_vector'("11"), left => bit_vector'("00"));
        assert bits = "0011" report "named vector call failed" severity failure;

        -- Assignment targets provide the expected return type.
        sum := decode('1');
        flag := decode('1');
        assert sum = 1 report "integer return overload failed" severity failure;
        assert flag report "boolean return overload failed" severity failure;
        sum := decode('0');
        flag := decode('0');
        assert sum = 0 report "integer decode of zero failed" severity failure;
        assert not flag report "boolean decode of zero failed" severity failure;

        -- Qualification can supply the expected return type explicitly.
        assert integer'(decode('1')) = 1
            report "qualified integer result failed" severity failure;
        assert boolean'(decode('1'))
            report "qualified boolean result failed" severity failure;

        -- The outer function's parameter types constrain nested calls.
        sum := combine(decode('1'), 4);
        flag := combine(decode('0'), false);
        assert sum = 5 report "nested integer overload failed" severity failure;
        assert not flag report "nested boolean overload failed" severity failure;

        -- A selected name identifies the package; its overloads still resolve.
        sum := work.overloading_pkg.combine(6, 7);
        assert sum = 13 report "selected-name call failed" severity failure;

        -- Both infix operator notation and explicit function notation work.
        result_point := a + b;
        assert result_point = point'(x => 7, y => 1)
            report "infix point addition failed" severity failure;
        result_point := "+"(a, b);
        assert result_point = point'(x => 7, y => 1)
            report "explicit operator call failed" severity failure;

        -- Deliberately invalid examples are kept commented out:
        -- sum := combine(1, true); -- No overload has these parameter types.
        -- assert decode('1') = decode('0'); -- Both return types fit equality.
        -- Subtypes such as natural and integer share a base type, so they
        -- cannot distinguish otherwise identical overload signatures.

        report "All overloaded function checks passed" severity note;
        wait;
    end process checks;
end architecture sim;
