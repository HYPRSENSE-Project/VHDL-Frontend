configuration top_config_useentity_1i4a_conf of top_config_useentity_1i4a is

    for rtl

        for u_lu : lu_4bit_4a
            use entity work.lu_4bit_4a(xor_arch);
        end for;

    end for;

end top_config_useentity_1i4a_conf;