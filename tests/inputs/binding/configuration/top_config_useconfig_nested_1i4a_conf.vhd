-- bind u_mid using a configuration which itself contains
-- a nested binding for lu_4bit_4a

configuration top_config_useconfig_nested_1i4a_conf
    of top_config_useconfig_nested_1i4a is

    for rtl

        for u_mid : mid_config_1i4a
            use configuration work.mid_config_1i4a_conf;
        end for;

    end for;

end top_config_useconfig_nested_1i4a_conf;