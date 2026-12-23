entity e is


end;
architecture rtl of e is

begin
g: if yes: cond generate signal local : bit; begin q <= local; end yes; elsif maybe: other generate begin q <= b; end maybe; else no: generate q <= c; end no; end generate g;
end;
