-- configuration binding u_lu0 to or_arch and all remaining lu_4bit_4a instances to xor_arch

configuration top_config_useentity_3i4a_conf of top_config_useentity_3i4a is

    for rtl

        for u_lu0 : lu_4bit_4a
            use entity work.lu_4bit_4a(or_arch);
        end for;

        for others : lu_4bit_4a
            use entity work.lu_4bit_4a(xor_arch);
        end for;

    end for;

end top_config_useentity_3i4a_conf;