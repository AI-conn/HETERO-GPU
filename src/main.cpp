#include "hetero.h"
#include <dlfcn.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cctype>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <mutex>
#include <set>
#include <string>
#include <thread>
#include <vector>
namespace fs=std::filesystem;
using u64=uint64_t;
static const u64 MiB=1ULL<<20;
static std::string read(const fs::path&p){std::ifstream f(p);std::string s;f>>s;return s;}
static std::string bdf(std::string p){for(auto&c:p)c=tolower((unsigned char)c);auto colon=p.find(':');if(colon!=std::string::npos&&colon>4)return p.substr(colon-4);if(p.size()==7)return "0000:"+p;return p;}
static int sys_temp(const std::string&p){if(p.empty())return -1;std::error_code ec;int v=-1;auto root=fs::path("/sys/bus/pci/devices")/bdf(p)/"hwmon";for(auto& h:fs::directory_iterator(root,ec)){std::error_code ec2;for(auto& f:fs::directory_iterator(h.path(),ec2)){auto n=f.path().filename().string();if(n.rfind("temp",0)==0&&n.size()>6&&n.substr(n.size()-6)=="_input"){try{int t=std::stoi(read(f.path()))/1000;if(t>=0&&t<200)v=std::max(v,t);}catch(...){}}}}return v;}
// NVML fallback for NVIDIA cards without a Linux hwmon temperature sensor.
static int temp(const std::string&p){int t=sys_temp(p);if(t>=0||p.empty())return t;auto path=fs::path("/sys/bus/pci/devices")/bdf(p)/"vendor";if(read(path)!="0x10de")return -1;
 struct NV {void*h=dlopen("libnvidia-ml.so.1",RTLD_NOW|RTLD_LOCAL);using Init=int(*)();using Handle=int(*)(const char*,void**);using Temp=int(*)(void*,unsigned,unsigned*);Handle get=nullptr;Temp query=nullptr;bool ready=false;NV(){if(!h)return;auto init=(Init)dlsym(h,"nvmlInit_v2");get=(Handle)dlsym(h,"nvmlDeviceGetHandleByPciBusId_v2");query=(Temp)dlsym(h,"nvmlDeviceGetTemperature");ready=init&&get&&query&&init()==0;}~NV(){if(h){if(ready){auto stop=(Init)dlsym(h,"nvmlShutdown");if(stop)stop();}dlclose(h);}}};static NV nv;void* dev=nullptr;unsigned value=0;if(nv.ready&&nv.get(bdf(p).c_str(),&dev)==0&&nv.query(dev,0,&value)==0&&value<200)return (int)value;return -1;}
static bool require_temp=false;
static void pci(){std::error_code ec;for(auto& p:fs::directory_iterator("/sys/bus/pci/devices",ec)){auto c=read(p.path()/"class");if(c.rfind("0x03",0)!=0)continue;auto v=read(p.path()/"vendor"),sv=read(p.path()/"subsystem_vendor");std::cout<<p.path().filename().string()<<" vendor="<<(v=="0x1002"?"AMD":v=="0x10de"?"NVIDIA":v)<<" subsystem="<<(sv=="0x1462"?"MSI":sv)<<" device="<<read(p.path()/"device")<<"\n";}}
struct Plugin{void*h;const hg_api*a;};
struct Device{const hg_api*a;int id;hg_device d;bool bad=false;u64 completed=0;};
static std::string key(const Device&d){return std::string(d.a->backend)+":"+std::to_string(d.id);}
static u64 capacity(const hg_device&d){u64 reserve=std::max(256*MiB,d.total/5);return d.free>reserve?(d.free-reserve)/8:0;}
static bool healthy(Device&d,int limit,std::string&why){char e[512]{};if(d.a->info(d.id,&d.d,e,sizeof(e))){why=e;return false;}int t=temp(d.d.pci);if(t<0&&require_temp){why="temperature unavailable";return false;}if(t>=limit){why="thermal threshold: "+std::to_string(t)+"C";return false;}if(!capacity(d.d)){why="insufficient free VRAM after reserve";return false;}return true;}
static u64 num(const char*s,u64 max){std::string t(s);if(t.empty()||t.find_first_not_of("0123456789")!=std::string::npos)throw std::runtime_error("invalid positive integer");auto v=std::stoull(t);if(!v||v>max)throw std::runtime_error("integer outside supported range");return v;}
int main(int argc,char**argv){try{
 std::string command=argc>1?argv[1]:"discover"; bool mock=false,require_all=false;u64 n=1048576,chunk=262144,bytes=16*MiB;int limit=90;std::string from,to,only;fs::path dir=fs::absolute(argv[0]).parent_path()/"plugins";
 for(int i=2;i<argc;i++){std::string a=argv[i];auto value=[&](){if(++i>=argc)throw std::runtime_error("missing value for "+a);return argv[i];};if(a=="--mock")mock=true;else if(a=="--require-temp")require_temp=true;else if(a=="--require-all")require_all=true;else if(a=="--device")only=value();else if(a=="--plugins")dir=value();else if(a=="--elements")n=num(value(),67108864);else if(a=="--chunk")chunk=num(value(),16777216);else if(a=="--mib")bytes=num(value(),512)*MiB;else if(a=="--max-temp")limit=num(value(),120);else if(a=="--from")from=value();else if(a=="--to")to=value();else throw std::runtime_error("unknown option: "+a);}
 if(command=="help"||command=="--help"){std::cout<<"discover | bench [--elements N --chunk N --max-temp C] | transfer --from cuda:0 --to hip:0 [--mib N] | self-test; all accept --mock, --plugins DIR, --device BACKEND:ID, --require-temp, --require-all (bench/self-test)\n";return 0;}
 if(command!="discover"&&command!="bench"&&command!="transfer"&&command!="self-test")throw std::runtime_error("unknown command");
 std::vector<Plugin> plugins; std::vector<Device> ds;std::set<std::string> seen;
 for(auto name:mock?std::vector<std::string>{"mock"}:std::vector<std::string>{"cuda","hip"}){auto path=dir/("libhg_"+name+".so");void*h=dlopen(path.c_str(),RTLD_NOW|RTLD_LOCAL);if(!h){std::cerr<<name<<": unavailable: "<<dlerror()<<"\n";continue;}auto get=(hg_get_api_fn)dlsym(h,"hg_get_api");auto a=get?get():nullptr;if(!a||a->abi!=HG_ABI){std::cerr<<name<<": ABI mismatch\n";dlclose(h);continue;}plugins.push_back({h,a});char e[512]{};int count=a->count(e,sizeof(e));if(count<0){std::cerr<<name<<": "<<e<<"\n";continue;}for(int j=0;j<count;j++){hg_device d{};if(a->info(j,&d,e,sizeof(e))){std::cerr<<name<<":"<<j<<": "<<e<<"\n";continue;}auto p=bdf(d.pci);if(!p.empty()&&!seen.insert(p).second){std::cerr<<"duplicate PCI device skipped: "<<p<<"\n";continue;}ds.push_back({a,j,d});}}
 if(!only.empty()){ds.erase(std::remove_if(ds.begin(),ds.end(),[&](const Device&d){return key(d)!=only;}),ds.end());}
 if(mock)std::cout<<"SIMULATION ONLY — NO GPU EXECUTION\n";
 if(command=="discover"){pci();for(auto&d:ds){auto sv=read(fs::path("/sys/bus/pci/devices")/bdf(d.d.pci)/"subsystem_vendor");int t=temp(d.d.pci);std::cout<<key(d)<<" "<<d.d.name<<" pci="<<d.d.pci<<" board="<<(sv=="0x1462"?"MSI":sv.empty()?"unknown":sv)<<" total_MiB="<<d.d.total/MiB<<" free_MiB="<<d.d.free/MiB<<" temperature="<<(t<0?"unavailable":std::to_string(t)+"C")<<"\n";}return ds.empty()?2:0;}
 if(!mock&&!require_temp)std::cerr<<"NOTE: unknown temperature does not block execution; use --require-temp to fail closed.\n";
 if(ds.empty())throw std::runtime_error("no usable backend devices; run discover and build vendor plugins");
 if(command=="transfer"){auto find=[&](const std::string&k)->Device&{for(auto&d:ds)if(key(d)==k)return d;throw std::runtime_error("unknown device: "+k);};auto &a=find(from),&b=find(to);if(&a==&b)throw std::runtime_error("select two different devices");std::string why;if(!healthy(a,limit,why)||!healthy(b,limit,why))throw std::runtime_error(why);if(bytes>capacity(a.d)*8||bytes>capacity(b.d)*8)throw std::runtime_error("transfer exceeds VRAM budget");std::vector<unsigned char>x(bytes),stage(bytes),out(bytes);for(u64 i=0;i<bytes;i++)x[i]=(i*31+7)%251;char e[512]{};auto start=std::chrono::steady_clock::now();if(a.a->roundtrip(a.id,x.data(),stage.data(),bytes,e,sizeof(e))||b.a->roundtrip(b.id,stage.data(),out.data(),bytes,e,sizeof(e)))throw std::runtime_error(e);double sec=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();if(x!=out)throw std::runtime_error("transfer verification FAILED");std::cout<<"PASS host-staged four-leg roundtrip payload_MiB="<<bytes/MiB<<" seconds="<<sec<<" effective_payload_MiB/s="<<(bytes/MiB)/sec<<"\n";return 0;}
 if(command=="self-test"){n=1048579;chunk=65536;}
 std::vector<float>x(n),y(n),out(n,NAN);for(u64 i=0;i<n;i++){x[i]=float(i%251);y[i]=float(i%127);}
 std::atomic<u64> next{0};std::mutex m;std::vector<std::pair<u64,u64>> failed;auto start=std::chrono::steady_clock::now();
 auto execute=[&](Device&d,u64 pos,u64 len){std::string why;char err[512]{};if(!healthy(d,limit,why)||len>capacity(d.d)){if(why.empty())why="chunk exceeds refreshed VRAM budget";std::lock_guard<std::mutex>l(m);std::cerr<<key(d)<<": "<<why<<"\n";return false;}if(d.a->axpy(d.id,x.data()+pos,y.data()+pos,out.data()+pos,len,2.0f,err,sizeof(err))){std::lock_guard<std::mutex>l(m);std::cerr<<key(d)<<": "<<err<<"\n";return false;}d.completed+=len;return true;};
 std::vector<std::thread> workers;for(auto&d:ds)workers.emplace_back([&,dp=&d]{auto&dev=*dp;std::string why;if(!healthy(dev,limit,why)){dev.bad=true;std::lock_guard<std::mutex>l(m);std::cerr<<key(dev)<<": "<<why<<"\n";return;}u64 block=std::min(chunk,capacity(dev.d));while(true){u64 p=next.fetch_add(block);if(p>=n)break;u64 len=std::min(block,n-p);if(!execute(dev,p,len)){dev.bad=true;std::lock_guard<std::mutex>l(m);failed.push_back({p,len});break;}}});for(auto&t:workers)t.join();
 u64 tail=std::min(next.load(),n);if(tail<n)failed.push_back({tail,n-tail});for(auto [p,len]:failed){while(len){bool ok=false;for(auto&d:ds)if(!d.bad){u64 take=std::min({len,chunk,capacity(d.d)});if(take&&execute(d,p,take)){p+=take;len-=take;ok=true;break;}d.bad=true;}if(!ok)throw std::runtime_error("no healthy device for outstanding work");}}
 for(u64 i=0;i<n;i++)if(!std::isfinite(out[i])||out[i]!=(2*x[i]+y[i]))throw std::runtime_error("result verification FAILED at "+std::to_string(i));
 double sec=std::chrono::duration<double>(std::chrono::steady_clock::now()-start).count();for(auto&d:ds)std::cout<<key(d)<<" elements="<<d.completed<<" state="<<(d.bad?"quarantined":"available")<<"\n";if(require_all&&std::any_of(ds.begin(),ds.end(),[](const Device&d){return d.bad||!d.completed;}))throw std::runtime_error("not every selected GPU completed work");std::cout<<"PASS exact AXPY elements="<<n<<" seconds="<<sec<<" elements/s="<<n/sec<<"\n";return 0;
 }catch(const std::exception&e){std::cerr<<"ERROR: "<<e.what()<<"\n";return 1;}}
