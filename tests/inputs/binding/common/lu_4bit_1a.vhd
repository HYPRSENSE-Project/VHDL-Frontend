--4bit logic unit (lu) with one architecture (and)

library ieee;
use ieee.std_logic_1164.ALL;

entity lu_4bit_1a is
    port (
        a_i      : in  std_logic_vector(3 downto 0);
        b_i      : in  std_logic_vector(3 downto 0);
        result_o : out std_logic_vector(3 downto 0)
    );
end lu_4bit_1a;

architecture and_arch of lu_4bit_1a is
begin
    result_o <= a_i and b_i;
end and_arch;