entity e is

end entity e;
architecture rtl of e is

begin
process

begin
v := (0 => a, 1 => b, others => c);
end process;
end architecture rtl;
