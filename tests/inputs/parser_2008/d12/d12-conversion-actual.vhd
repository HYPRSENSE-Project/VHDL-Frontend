entity e is end;
architecture rtl of e is

begin
u: entity work.child port map(q => conv(x));
end;
