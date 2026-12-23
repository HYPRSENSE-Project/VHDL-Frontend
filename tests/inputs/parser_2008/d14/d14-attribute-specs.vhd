entity e is


end;
architecture rtl of e is
attribute flag : boolean; attribute flag of a,b : signal is true; attribute flag of all : signal is false; attribute flag of others : signal is true;
begin

end;
