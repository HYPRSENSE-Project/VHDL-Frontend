entity e is
generic(type t; n : integer := 1; function f(x : t) return t is <>; procedure p is work.default_p; package q is new work.template generic map(<>));

end;
