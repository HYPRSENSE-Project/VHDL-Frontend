entity e is


end;
architecture rtl of e is
type lock_t is protected body variable busy : boolean := false; procedure take is begin busy := true; end; end protected body;
begin

end;
