-- configuration of the middle-level entity
-- binds u_lu to xor_arch of lu_4bit_4a

configuration mid_config_1i4a_conf of mid_config_1i4a is

    for rtl

        for u_lu : lu_4bit_4a
            use entity work.lu_4bit_4a(xor_arch);
        end for;

    end for;

end mid_config_1i4a_conf;