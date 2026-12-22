entity e is

end entity e;
architecture rtl of e is

begin
process

begin
wait on a,b until cond;
end process;
end architecture rtl;
