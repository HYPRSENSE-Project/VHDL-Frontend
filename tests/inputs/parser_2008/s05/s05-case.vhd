entity e is

end entity e;
architecture rtl of e is

begin
process

begin
case sel is when 0|1 => null; when others => null; end case;
end process;
end architecture rtl;
