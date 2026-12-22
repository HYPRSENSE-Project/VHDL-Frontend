entity e is

end entity e;
architecture rtl of e is

begin
g: case sel generate when 0 => q <= a; when others => q <= b; end generate;
end architecture rtl;
