-- top with configuration binding using "use configuration"
-- 1 instance of 1 logic unit with 4 architectures available

library ieee;
use ieee.std_logic_1164.all;

entity top_config_useconfig_1i4a is
    port (
        top_a_i      : in  std_logic_vector(3 downto 0);
        top_b_i      : in  std_logic_vector(3 downto 0);
        top_result_o : out std_logic_vector(3 downto 0)
    );
end top_config_useconfig_1i4a;

architecture rtl of top_config_useconfig_1i4a is

    component lu_4bit_4a
        port (
            a_i      : in  std_logic_vector(3 downto 0);
            b_i      : in  std_logic_vector(3 downto 0);
            result_o : out std_logic_vector(3 downto 0)
        );
    end component;

begin

    u_lu : lu_4bit_4a
        port map (
            a_i      => top_a_i,
            b_i      => top_b_i,
            result_o => top_result_o
        );

end rtl;