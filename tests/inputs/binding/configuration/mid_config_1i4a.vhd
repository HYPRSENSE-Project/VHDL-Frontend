-- middle-level entity with 1 component instance
-- 1 logic unit with 4 architectures available

library ieee;
use ieee.std_logic_1164.all;

entity mid_config_1i4a is
    port (
        a_i      : in  std_logic_vector(3 downto 0);
        b_i      : in  std_logic_vector(3 downto 0);
        result_o : out std_logic_vector(3 downto 0)
    );
end mid_config_1i4a;

architecture rtl of mid_config_1i4a is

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
            a_i      => a_i,
            b_i      => b_i,
            result_o => result_o
        );

end rtl;