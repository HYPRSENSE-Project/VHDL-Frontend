-- top with direct configuration instantiation
-- directly instantiates a configuration of the middle-level entity
-- nested configuration binds 1 logic unit with 4 architectures available

library ieee;
use ieee.std_logic_1164.all;

entity top_config_directconfig_nested_1i4a is
    port (
        top_a_i      : in  std_logic_vector(3 downto 0);
        top_b_i      : in  std_logic_vector(3 downto 0);
        top_result_o : out std_logic_vector(3 downto 0)
    );
end top_config_directconfig_nested_1i4a;

architecture rtl of top_config_directconfig_nested_1i4a is

begin

    u_mid : configuration work.mid_config_1i4a_conf
        port map (
            a_i      => top_a_i,
            b_i      => top_b_i,
            result_o => top_result_o
        );

end rtl;