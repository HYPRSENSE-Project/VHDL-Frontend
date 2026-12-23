entity e is


end;
architecture rtl of e is

begin
process

begin
v := a'delayed(5 ns);
end process;
end;
