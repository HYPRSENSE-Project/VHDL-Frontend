entity e is


end;
architecture rtl of e is
type lock_t is protected procedure take; impure function held return boolean; end protected lock_t;
begin

end;
