@echo off
rem Cool Boarders 2 PC : double-clic pour jouer, ou glisser un disque (.chd .cue .iso .bin) sur ce fichier.
rem Le travail est fait par LANCER.ps1 (choix du disque, BIOS, lancement de cb2native.exe).
powershell -NoProfile -ExecutionPolicy Bypass -WindowStyle Hidden -File "%~dp0LANCER.ps1" %1
