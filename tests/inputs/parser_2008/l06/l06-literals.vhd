entity e is

end entity e;
architecture rtl of e is

begin
process

begin
v := "a""b--/*";
v := 'x';
v := "";
end process;
end architecture rtl;
