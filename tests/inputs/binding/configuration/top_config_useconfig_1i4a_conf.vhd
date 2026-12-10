-- bind u_lu through another configuration declaration

configuration top_config_useconfig_1i4a_conf of top_config_useconfig_1i4a is

    for rtl

        for u_lu : lu_4bit_4a
            use configuration work.lu_4bit_4a_conf;
        end for;

    end for;

end top_config_useconfig_1i4a_conf;
