entity e is


end;
architecture rtl of e is
function f is new work.generic_f [integer return integer] generic map(t => integer);
begin

end;
