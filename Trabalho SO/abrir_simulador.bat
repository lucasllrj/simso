@echo off
rem Abre o Ubuntu (WSL) nesta pasta, compila e roda o simulador no caso base.
rem Depois o terminal fica aberto para voce rodar outros comandos.
cd /d "%~dp0"
wsl.exe -d Ubuntu -- bash -c "gcc -Wall -o simulador simulador.c -lm && ./simulador --entrada casos/caso_base.txt; echo; echo 'Exemplos:'; echo '  ./simulador --alg RR --entrada casos/caso_base.txt --delay 300'; echo '  ./simulador --entrada casos/caso_ociosidade.txt --html saida/ociosidade.html'; exec bash"
