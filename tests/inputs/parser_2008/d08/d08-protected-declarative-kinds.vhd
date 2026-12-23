entity e is end;
architecture rtl of e is
type t is protected procedure p is new work.generic_p; attribute flag of p : procedure is true; use work.p.all; end protected;
begin

end;
