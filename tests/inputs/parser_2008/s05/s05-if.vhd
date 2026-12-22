entity e is

end entity e;
architecture rtl of e is

begin
process

begin
if cond then null; elsif other then null; else null; end if;
end process;
end architecture rtl;
