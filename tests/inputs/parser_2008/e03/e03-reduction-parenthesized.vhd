entity e is end;
architecture rtl of e is
begin
process begin
v := (and a) and b;
end process;
end architecture;
