entity e is

end entity e;
architecture rtl of e is

begin
process

begin
with sel select q <= a when 0, b when others;
end process;
end architecture rtl;
