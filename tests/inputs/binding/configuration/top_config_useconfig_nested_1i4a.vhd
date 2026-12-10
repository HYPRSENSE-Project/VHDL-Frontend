-- top with component instance bound through "use configuration"
-- referenced configuration also contains a nested component binding

library ieee;
use ieee.std_logic_1164.all;

entity top_config_useconfig_nested_1i4a is
    port (
        top_a_i      : in  std_logic_vector(3 downto 0);
        top_b_i      : in  std_logic_vector(3 downto 0);
        top_result_o : out std_logic_vector(3 downto 0)
    );
end top_config_useconfig_nested_1i4a;

architecture rtl of top_config_useconfig_nested_1i4a is

    component mid_config_1i4a
        port (
            a_i      : in  std_logic_vector(3 downto 0);
            b_i      : in  std_logic_vector(3 downto 0);
            result_o : out std_logic_vector(3 downto 0)
        );
    end component;

begin

    u_mid : mid_config_1i4a
        port map (
            a_i      => top_a_i,
            b_i      => top_b_i,
            result_o => top_result_o
        );

end rtl;