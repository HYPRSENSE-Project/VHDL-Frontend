entity e is

end entity e;
architecture rtl of e is

begin
process

begin
v := a.b;
v := a.all;
v := a(3 downto 0);
v := a'length;
end process;
end architecture rtl;
