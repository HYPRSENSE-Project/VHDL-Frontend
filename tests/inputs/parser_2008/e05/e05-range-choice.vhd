entity e is end;
architecture rtl of e is

begin
process begin v := (0 to 2 => a, others => b); end process;
end architecture;
