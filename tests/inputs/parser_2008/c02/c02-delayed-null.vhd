library ieee;
use ieee.std_logic_1164.all;

entity delayed_null is
end entity delayed_null;

architecture rtl of delayed_null is
    signal q : std_logic bus := '0';
begin
    guard_region : block (true)
    begin
        q <= guarded null after 5 ns;
    end block guard_region;
end architecture rtl;
