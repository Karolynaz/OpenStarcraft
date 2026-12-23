// Look up numbered continuations of the local portrait clips. The portable
// exporter only prepares variant zero. Keep the others private in build/.
#include "original_archive.h"
#include "bwgame.h"
#include <fstream>
int main(int argc,char** argv){
    if(argc!=3)return 2;
    auto files=data_loading::data_files_directory(argv[1]);
    data_loading::mpq_file<DiscReader> bw(a_string(argv[1])+"/BroodWar.mpq"),sc(a_string(argv[1])+"/StarCraft.mpq");
    a_vector<uint8_t> data;
    files(data,"arr/portdata.dat");
    string_table_data names;
    files(names.data,"arr/portdata.tbl");
    if(data.size()!=1320 || names.data.size()<2)return 1;
    for(unsigned i=0;i<220;++i){
        auto n=data_loading::value_at<uint32_t,true>(data.data()+4*i);
        if(!n || n>data_loading::value_at<uint16_t,true>(names.data.data()))continue;
        a_string prefix="portrait/"+names[n];
        for(auto& c:prefix)if(c=='\\')c='/';
        for(unsigned j=1;j<=9;++j){
            auto path=prefix+char('0'+j)+".smk";
            a_vector<uint8_t> bytes;
            bool found=false;
            for(auto& archive:files.mpqs)if(extract(archive,path,bytes)){found=true;break;}
            if(!found && !extract(bw,path,bytes) && !extract(sc,path,bytes))break;
            std::ofstream out(std::string(argv[2])+"/portrait-"+std::to_string(i%110)+(i>=110?"-talk":"-idle")+std::to_string(j)+".smk",std::ios::binary);
            if(!out.write((char*)bytes.data(),bytes.size()))return 1;
        }
    }
}
