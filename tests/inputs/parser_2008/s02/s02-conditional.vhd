entity e is

end entity e;
architecture rtl of e is

begin
process

begin
q <= a when cond else b;
end process;
end architecture rtl;
