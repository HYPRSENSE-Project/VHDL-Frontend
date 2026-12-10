--4bit logic unit (lu) with four different architectures (and, or, xor, nor)

library ieee;
use ieee.std_logic_1164.ALL;

entity lu_4bit_4a is
    port (
        a_i      : in  std_logic_vector(3 downto 0);
        b_i      : in  std_logic_vector(3 downto 0);
        result_o : out std_logic_vector(3 downto 0)
    );
end lu_4bit_4a;

architecture and_arch of lu_4bit_4a is
begin
    result_o <= a_i and b_i;
end and_arch;

architecture or_arch of lu_4bit_4a is
begin
    result_o <= a_i or b_i;
end or_arch;

architecture xor_arch of lu_4bit_4a is
begin
    result_o <= a_i xor b_i;
end xor_arch;

architecture nor_arch of lu_4bit_4a is
begin
    result_o <= a_i nor b_i;
end nor_arch;