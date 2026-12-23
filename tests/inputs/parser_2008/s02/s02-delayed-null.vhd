library ieee;
use ieee.std_logic_1164.all;

entity delayed_null is
end entity delayed_null;

architecture rtl of delayed_null is
    signal q : std_logic bus := '0';
begin
    process
    begin
        q <= null after 5 ns;
        wait;
    end process;
end architecture rtl;
