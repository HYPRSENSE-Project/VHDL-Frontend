entity e is

end entity e;
architecture rtl of e is

begin
process

begin
q <= a after 5 ns, b after 10 ns;
end process;
end architecture rtl;
