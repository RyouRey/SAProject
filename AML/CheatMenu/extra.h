// CheatMenu 1.3 - fitur tambahan (skrip CLEO: misi, penumpang, pakaian, TransFender; fitur ARM CheatMenu).
// Sebagian besar memakai perintah skrip game (scm.h), jadi perilakunya sama dengan skrip CLEO / skrip misi.
#pragma once

void Extra_Resolve(void* (*sym)(const char*));
bool Extra_Handles(int id);              // id ini dijalankan extra.cpp
bool Extra_Available(int id);
bool Extra_GetToggle(int id);
int  Extra_LiveChoice(int id, int sel);
void Extra_Exec(int id, int val);        // thread game
void Extra_Tick();                       // tiap frame, thread game (awal CGame::Process)
void Extra_LogStatus();
