entity e is


end;
architecture rtl of e is

begin
process

begin
p; p(a,b); outer: loop next outer when cond; exit outer when done; end loop outer; labelled: null;
end process;
end;
