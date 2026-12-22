entity e is end;
architecture rtl of e is

begin
g: if yes: cond generate begin q <= a; end yes; else no: generate q <= b; end no; end generate;
end architecture;
