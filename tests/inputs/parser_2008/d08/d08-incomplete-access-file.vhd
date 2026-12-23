entity e is


end;
architecture rtl of e is
type link; type ptr is access link; type link is record value : integer; next_link : ptr; end record; type ints is file of integer;
begin

end;
