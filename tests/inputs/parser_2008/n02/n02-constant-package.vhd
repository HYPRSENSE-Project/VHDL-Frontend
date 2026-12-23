entity e is


end;
architecture rtl of e is

begin
process

begin
v := << constant @lib.pkg.q : bit_vector(3 downto 0) >>;
end process;
end;
