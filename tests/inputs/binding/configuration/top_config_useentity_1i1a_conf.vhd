configuration top_config_useentity_1i1a_conf of top_config_useentity_1i1a is

    for rtl

        for u_lu : lu_4bit_1a
            use entity work.lu_4bit_1a(and_arch);
        end for;

    end for;

end top_config_useentity_1i1a_conf;