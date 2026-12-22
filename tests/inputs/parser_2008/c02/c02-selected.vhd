entity e is

end entity e;
architecture rtl of e is

begin
with sel select q <= a when 0, b when others;
end architecture rtl;
