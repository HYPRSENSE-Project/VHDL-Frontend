entity e is


end;
architecture rtl of e is
for all : child use entity work.impl(rtl) generic map(2) port map(a => b);
begin

end;
