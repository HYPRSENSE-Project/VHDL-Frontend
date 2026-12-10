-- top with configuration using "others"
-- 3 instances of 1 logic unit with 4 architectures available

library ieee;
use ieee.std_logic_1164.all;

entity top_config_useentity_3i4a is
    port (
        top_a0_i      : in  std_logic_vector(3 downto 0);
        top_b0_i      : in  std_logic_vector(3 downto 0);
        top_result0_o : out std_logic_vector(3 downto 0);

        top_a1_i      : in  std_logic_vector(3 downto 0);
        top_b1_i      : in  std_logic_vector(3 downto 0);
        top_result1_o : out std_logic_vector(3 downto 0);

        top_a2_i      : in  std_logic_vector(3 downto 0);
        top_b2_i      : in  std_logic_vector(3 downto 0);
        top_result2_o : out std_logic_vector(3 downto 0)
    );
end top_config_useentity_3i4a;

architecture rtl of top_config_useentity_3i4a is

    component lu_4bit_4a
        port (
            a_i      : in  std_logic_vector(3 downto 0);
            b_i      : in  std_logic_vector(3 downto 0);
            result_o : out std_logic_vector(3 downto 0)
        );
    end component;

begin

    u_lu0 : lu_4bit_4a
        port map (
            a_i      => top_a0_i,
            b_i      => top_b0_i,
            result_o => top_result0_o
        );

    u_lu1 : lu_4bit_4a
        port map (
            a_i      => top_a1_i,
            b_i      => top_b1_i,
            result_o => top_result1_o
        );

    u_lu2 : lu_4bit_4a
        port map (
            a_i      => top_a2_i,
            b_i      => top_b2_i,
            result_o => top_result2_o
        );

end rtl;