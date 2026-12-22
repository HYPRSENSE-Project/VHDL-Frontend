entity e is

end entity e;
architecture rtl of e is

begin
process

begin
wait until cond for 10 ns;
end process;
end architecture rtl;
