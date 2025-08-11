clang main.c -o servidor
./servidor
clang main2.c -o servidor
./servidor
clang main3.c -o servidor
./servidor
pytest test.py -v


curl -i http://localhost:3000/
curl -i http://localhost:3000/usuarios
curl -i -X POST http://localhost:3000/usuarios -d 'hola'
curl -i -X PATCH http://localhost:3000/usuarios
curl -i http://localhost:3000/ping
