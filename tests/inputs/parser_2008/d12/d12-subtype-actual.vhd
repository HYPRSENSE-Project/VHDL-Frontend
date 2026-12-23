entity e is end;
architecture rtl of e is

begin
u: entity work.child generic map(t => integer range 0 to 3);
end;
