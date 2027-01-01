#pragma once
#include "title_figures.h"
#include "draw2d.h"
#include <sstream>
#include <map>
namespace pc {
inline std::string clip_path(const std::string& name){
	char* base=SDL_GetBasePath();
	std::string path=std::string(base?base:"")+"menu-art/"+name+".fig";
	SDL_free(base);
	return path;
}
struct Faces {
	std::map<unsigned,TitleFigures> clips;
	bool draw(Canvas& c,unsigned id,bool talk,unsigned ms,int x,int y,int w,int h){
		auto& clip=clips[id];
		if(!clip.tried){clip.tried=true;clip.load_full(clip_path("face-"+std::to_string(id)));}
		const auto key="p"+std::to_string(id)+(talk?"_talk":"_idle");
		auto length=[](const TitleFigures::Anim& a){return unsigned(a.frames.size()*1000/a.fps);};
		unsigned total=0;
		for(auto& a:clip.anims)if(a.name.find(key)==0)total+=length(a);
		if(!total)return false;
		ms%=total;
		TitleFigures::Anim* a=nullptr;
		for(auto& part:clip.anims)if(part.name.find(key)==0){
			if(ms<length(part)){a=&part;break;}
			ms-=length(part);
		}
		if(!a || !clip.decode(*a,int(uint64_t(ms)*a->fps/1000)))return false;
		for(int j=0;j<h;++j)for(int i=0;i<w;++i)
			c.blend(x+i,y+j,a->px[j*a->h/h*a->w+i*a->w/w],1);
		return true;
	}
};
// Whole lines rise from the lower edge while the words are spoken, fading over
// one line height at both edges. One row stays free when the voice ends.
inline void rising_lines(Canvas& cv,const Font& font,const std::vector<std::string>& lines,int x,int y,int height,int step,float risen,uint32_t color,bool shadow){
	for(int i=0;i<int(lines.size());++i){
		const float top=y+height-risen+i*step;
		const float seen=std::min(1.f,std::min((top+step-y)/step,(y+height-top)/step));
		if(seen<=.02f || lines[i].empty())continue;
		for(int pass=shadow?1:0;pass>=0;--pass)
			font.draw(lines[i],x+pass,int(std::lround(top))+pass,[&](int a,int b,uint8_t alpha){cv.blend(a,b,pass?0xff000000:color,alpha/255.f*seen);});
	}
}
inline void crawl(Canvas& cv,const Font& font,const std::string& msg,int x,int y,int width,int rows,int step,unsigned ms,unsigned duration){
	std::vector<std::string> lines;
	std::istringstream input(msg);
	std::string para,word;
	while(std::getline(input,para)){
		std::istringstream words(para);
		bool first=true;
		while(words>>word){
			if(first || font.width(lines.back()+" "+word)>width){lines.emplace_back();first=false;}
			auto& l=lines.back();
			if(!l.empty())l+=' ';
			l+=word;
		}
	}
	if(lines.empty())return;
	const float part=std::min(1.f,ms/std::max(1.f,duration*.92f));
	rising_lines(cv,font,lines,x,y,rows*step,step,(1+lines.size()*part)*step,0xffc7d2ff,true);
}
// Wrap whole words before revealing them. Only the arrival of an overflowing
// line moves the viewport, with fractional progress clipped at both edges.
inline void speech(Canvas& cv,const Font& font,const std::string& msg,int x,int y,int width,int rows,int step,unsigned ms,unsigned duration,const Font* label_font=nullptr){
	// Only transmissions have a separate speaker line. Briefing prose keeps its paragraphs.
	std::string label;
	size_t body=0;
	if(label_font){
		auto sep=msg.find_first_of("\n:");
		if(sep>0 && sep<=32 && (msg[sep]=='\n' || msg.substr(0,sep)=="TIP" || msg.substr(0,sep)=="PATARIMAS")){
			label=msg.substr(0,sep)+":";
			body=msg.find_first_not_of(" :\n",sep);
			if(body==std::string::npos){body=0;label.clear();}
		}
	}
	const int indent=label.empty()?0:label_font->width(label)+4;
	std::vector<std::string> lines;
	std::vector<unsigned> starts;
	auto text=msg.substr(body);
	if(label_font)std::replace(text.begin(),text.end(),'\n',' ');
	std::istringstream input(text);
	std::string para,word;
	unsigned count=0;
	while(std::getline(input,para)){
		std::istringstream words(para);
		bool first=true;
		while(words>>word){
			if(first || font.width(lines.back()+" "+word)+(lines.size()==1?indent:0)>width){
				lines.emplace_back();starts.push_back(count);first=false;
			}
			auto& l=lines.back();
			if(!l.empty())l+=' ';
			l+=word;++count;
		}
	}
	if(!count)return;
	double interval=std::max(1.,double(duration)*.92/count);
	int shown=std::min(int(count),1+int(ms/interval));
	int line=int(std::lower_bound(starts.begin(),starts.end(),unsigned(shown))-starts.begin())-1;
	int scroll=std::max(0,line+1-rows)*step;
	if(scroll)scroll-=int(step*std::max(0.,1-(ms-starts[line]*interval)/std::min(260.,interval)));
	for(int i=std::max(0,line-rows);i<=line;++i){
		std::string s=lines[i];
		if(i==line){
			size_t end=0;
			for(unsigned n=starts[i];n<unsigned(shown);++n){
				end=s.find(' ',end+1);if(end==std::string::npos)break;
			}
			s=s.substr(0,end);
		}
		for(int shadow=1;shadow>=0;--shadow){
			int top=y+i*step-scroll+shadow;
			auto put=[&](int a,int b,uint8_t alpha){
				if(b>=y && b<y+rows*step)cv.blend(a,b,shadow?0xff000000:0xffc7d2ff,alpha/255.f);
			};
			if(i==0 && indent)label_font->draw(label,x+shadow,top,put);
			font.draw(s,x+shadow+(i==0?indent:0),top,put);
		}
	}
}
}
