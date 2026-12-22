entity e is

end entity e;
architecture rtl of e is

begin
process

begin
assert cond report "bad" severity error; report "ok" severity note;
end process;
end architecture rtl;
