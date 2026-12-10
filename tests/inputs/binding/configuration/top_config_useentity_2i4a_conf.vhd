-- configuration binding all instances of lu_4bit_4a to or_arch

configuration top_config_useentity_2i4a_conf of top_config_useentity_2i4a is

    for rtl

        for all : lu_4bit_4a
            use entity work.lu_4bit_4a(or_arch);
        end for;

    end for;

end top_config_useentity_2i4a_conf;