entity e is

end entity e;
architecture rtl of e is

begin
u: entity work.child(rtl) generic map(2) port map(a, q => b, r => open);
end architecture rtl;
