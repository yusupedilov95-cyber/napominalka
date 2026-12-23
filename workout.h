#pragma once

// Each item represents a whole exercise. A bilateral set includes both sides.
namespace workout {
struct Exercise {
    const wchar_t *name;
    int sets;
    const wchar_t *reps, *equipment, *hint;
    int low, high=0;
    int standard()const{return low==90&&high==120?120:low;}
    bool allowed(int seconds)const{return seconds==low||(high&&seconds>low&&seconds<=high&&(seconds-low)%30==0);}
    wstring times()const{
        return std::to_wstring(low)+(high?L"–"+std::to_wstring(high):wstring())+L" с";
    }
};
static constexpr Exercise plans[2][11]={
    {
        {L"Гоблет-приседания",3,L"10–15",L"1 × 13 кг",L"Держи гантель у груди.",90,120},
        {L"Тяга гантелей в наклоне к поясу",3,L"10–15",L"2 × 13 кг",L"Локти близко к корпусу. Тяни гантели к тазу.",120},
        {L"Отжимания от пола",3,L"14–20",L"Без инвентаря",L"Держи корпус ровно.",90,120},
        {L"Румынская тяга",3,L"10–15",L"2 × 13 кг",L"Отводи таз назад, держи гантели близко к ногам.",120},
        {L"Жим гантелей лёжа на полу",3,L"8–15",L"2 × 13 кг  ·  коврик",L"Плавно опускай гантели к груди.",120},
        {L"Пуловер с гантелью лёжа",3,L"10–15",L"1 × 13 кг  ·  коврик",L"Держи одну гантель двумя руками.",90},
        {L"Подъёмы на носки стоя",3,L"15–25",L"2 × 13 кг",L"Двигайся плавно, без раскачивания.",60,90},
        {L"Махи гантелями в стороны",3,L"12–20",L"2 × 5 кг",L"Переставь гантели на 5 кг. Опускай за 2–3 секунды.",90},
        {L"Разведение резинки перед собой",3,L"15–20",L"Оранжевая резинка",L"Задержись на секунду в разведённом положении.",60,90},
        {L"Обратные скручивания",2,L"12–20",L"Коврик",L"Поднимай таз без рывка.",60},
        {L"Планка",3,L"30–60 с",L"Коврик",L"Держи корпус ровно, дыши свободно.",60}
    },{
        {L"Жим гантелей стоя над головой",3,L"8–12",L"2 × 13 кг",L"Не прогибай поясницу.",120,180},
        {L"Болгарские сплит-приседания",3,L"8–12 на ногу",L"2 × 13 кг",L"Задняя нога на устойчивой опоре. Выполни обе стороны.",120,180},
        {L"Тяга гантелей с разведёнными локтями",3,L"10–15",L"2 × 13 кг или легче",L"В наклоне тяни к низу груди, локти под углом 45–60° к корпусу.",120},
        {L"Тяга резинки сидя",3,L"12–20",L"Голубая резинка",L"Резинка вокруг стоп. Тяни к поясу и сведи лопатки на секунду.",90},
        {L"Ягодичный мост",3,L"12–20",L"1 × 13 кг  ·  коврик",L"Расположи гантель на тазу.",90},
        {L"Подъёмы на бицепс",3,L"5–8",L"2 × 13 кг",L"Не раскачивай корпус.",120},
        {L"Разгибания из-за головы на трицепс",3,L"10–15",L"1 × 13 кг",L"Держи гантель двумя руками.",90},
        {L"Прогулка фермера",3,L"30–60 с",L"2 × 13 кг",L"Иди ровным шагом, удерживая гантели по бокам.",90},
        {L"Махи гантелями в стороны",3,L"12–20",L"2 × 5 кг",L"Переставь гантели на 5 кг. Опускай за 2–3 секунды.",90},
        {L"Разведение гантелей в наклоне",2,L"12–20",L"2 × 3–5 кг",L"Без рывков и раскачивания.",90},
        {L"Боковая планка",2,L"20–40 с на сторону",L"Коврик",L"Выполни на обе стороны.",60}
    }
};
constexpr int count=sizeof(plans[0])/sizeof(Exercise);
enum class Phase { Choose, Rest, Paused, Perform, Finished };
enum Command { Open=2200, PlanA, PlanB, Whole, Sets, Pause, Resume, SkipRest, Complete, Stop, Again, Time60, Time90, Time120, Time150, Time180, First=2220, Last=First+count-1 };

struct Session {
    Phase phase=Phase::Choose;
    bool bySet=true, signal=false, popup=false;
    int plan=0, index=0, first=0, set=1;
    ULONGLONG until=0, frozen=0;
    int seconds[2][count]={};
    int duration(int i)const{
        const auto &e=plans[plan][i];
        return e.allowed(seconds[plan][i])?seconds[plan][i]:e.standard();
    }
    ULONGLONG restMs()const{return duration(index)*1000ULL;}
    bool running()const{return phase==Phase::Rest||phase==Phase::Perform||phase==Phase::Paused;}
    const Exercise &item()const{return plans[plan][index];}
    bool anotherSet()const{return bySet&&set<item().sets;}
    bool finalStep()const{return index==count-1&&!anotherSet();}
    wstring title()const{return plan?L"Тренировка B":L"Тренировка A";}
    wstring setLabel()const{
        return L"Подход "+std::to_wstring(set)+L" из "+std::to_wstring(item().sets);
    }
    wstring position()const{
        wstring line=L"Упражнение "+std::to_wstring(index+1)+L" из "+std::to_wstring(count);
        if(bySet)line+=L"   ·   "+setLabel();
        return line;
    }
    wstring target()const{
        return (bySet?wstring():std::to_wstring(item().sets)+L" × ")+item().reps+L"   ·   "+item().equipment;
    }
    wstring next()const{
        if(anotherSet())return L"Далее   ·   Подход "+std::to_wstring(set+1)+L" из "+std::to_wstring(item().sets);
        if(finalStep())return L"Последний этап. После отметки тренировка завершится.";
        const Exercise &e=plans[plan][index+1];
        return wstring(L"Далее   ·   ")+e.name+L"   ·   "+e.equipment;
    }
    ULONGLONG remaining(ULONGLONG now)const{
        if(phase==Phase::Paused)return frozen;
        return phase==Phase::Rest&&until>now?until-now:0;
    }
    wstring clock(ULONGLONG now)const{
        unsigned left=(unsigned)((remaining(now)+999)/1000);
        wchar_t text[12];swprintf(text,12,L"%02u:%02u",left/60,left%60);return text;
    }
    void rest(ULONGLONG now){
        phase=Phase::Rest;until=now+restMs();signal=popup=false;
    }
    bool tick(ULONGLONG now){
        if(phase!=Phase::Rest||now<until)return false;
        phase=Phase::Perform;signal=popup=true;return true;
    }
    // Never infer completion from elapsed time. Ignore stale or double clicks.
    bool act(int cmd,ULONGLONG now){
        if(cmd==Stop||cmd==Again){
            if(cmd==Again&&phase!=Phase::Finished)return false;
            phase=Phase::Choose;signal=popup=false;return true;
        }
        if(phase==Phase::Choose){
            if(cmd==PlanA||cmd==PlanB)plan=cmd==PlanB;
            else if(cmd==Whole||cmd==Sets)bySet=cmd==Sets;
            else if(cmd>=First&&cmd<=Last){first=index=cmd-First;set=1;rest(now);}
            else return false;
            return true;
        }
        if((phase==Phase::Rest||phase==Phase::Paused)&&cmd>=Time60&&cmd<=Time180){
            int value=60+30*(cmd-Time60);
            if(!item().allowed(value))return false;
            if(tick(now))return true;
            ULONGLONG elapsed=restMs()-remaining(now);
            seconds[plan][index]=value;
            frozen=restMs()>elapsed?restMs()-elapsed:0;
            if(phase==Phase::Rest){until=now+frozen;tick(now);}
            return true;
        }
        if(phase==Phase::Rest&&cmd==Pause){
            if(tick(now))return true;
            frozen=remaining(now);phase=Phase::Paused;return true;
        }
        if(phase==Phase::Paused&&cmd==Resume){
            until=now+frozen;phase=Phase::Rest;return true;
        }
        if((phase==Phase::Rest||phase==Phase::Paused)&&cmd==SkipRest){
            phase=Phase::Perform;until=now;return true;
        }
        if(phase!=Phase::Perform||cmd!=Complete)return false;
        signal=popup=false;
        if(finalStep()){phase=Phase::Finished;return true;}
        if(anotherSet())++set;
        else{++index;set=1;}
        rest(now);return true;
    }
};
static Session session;
// Give someone exercising away from the keyboard time to finish. A forgotten
// window must not disable automatic screen protection indefinitely.
static bool inUse(){
    return session.phase==Phase::Rest||
        (session.phase==Phase::Perform&&GetTickCount64()<session.until+15*60000);
}
static wstring menuLabel(){
    auto &s=session;
    if(!s.running())return L"Тренировка…";
    return s.title()+L"   ·   "+(s.bySet?s.setLabel()+L"   ·   ":wstring())+
           (s.phase==Phase::Rest?s.clock(GetTickCount64()):
           s.phase==Phase::Paused?wstring(L"Пауза"):wstring(s.item().name));
}
}
