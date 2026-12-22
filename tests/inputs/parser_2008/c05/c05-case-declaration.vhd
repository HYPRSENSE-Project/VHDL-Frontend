entity e is end;
architecture rtl of e is

begin
g: case sel generate when yes: 0 => signal s : bit; begin q <= s; end yes; when others => q <= b; end generate;
end architecture;
