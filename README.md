# gta_isaac — Cidade Livre

Mini jogo de mundo aberto em 3D, feito em C com SDL2 e OpenGL 1.x. Tudo fica num único arquivo (`main.c`), sem imagens nem arquivos extras.

Você escolhe um carro na garagem e sai pela cidade à noite. Dá para fazer entregas, fugir da polícia, ir até a praia e o deserto, nadar no mar (cuidado com os tubarões!) e andar de jet ski, sempre com o seu parceiro de blocos ao lado.

## Como compilar e jogar

### Dependências

- `gcc` e `make`
- `pkg-config`
- SDL2
- OpenGL e GLU

Instalação:

```sh
# Arch / Omarchy
sudo pacman -S base-devel pkgconf sdl2 glu

# Debian / Ubuntu
sudo apt install build-essential pkg-config libsdl2-dev libglu1-mesa-dev
```

### Compilar e rodar

```sh
make        # compila e gera o executável ./cidade
make run    # compila (se precisar) e já abre o jogo
make clean  # apaga o executável
```

## Controles

### Na garagem

| Tecla | Ação |
|---|---|
| A / D ou ← / → | Trocar de carro |
| W / S ou ↑ / ↓ | Trocar a cor |
| Enter ou Espaço | Sair da garagem (você já começa dentro do carro) |

Na abertura, qualquer tecla pula o mascote e vai direto para a garagem.

### A pé

| Tecla | Ação |
|---|---|
| W / S | Andar para frente / para trás |
| A / D | Andar de lado |
| Mouse ou ← / → | Girar o personagem |
| Shift | Correr (nadando: braçada forte) |
| Clique ou Espaço | Atirar (a mira trava sozinha em alvos próximos) |
| E (ou F) | Entrar / sair do carro ou jet ski mais próximo |

### No carro / jet ski

| Tecla | Ação |
|---|---|
| W / ↑ | Acelerar |
| S / ↓ | Frear e dar ré |
| A / D ou ← / → | Virar |
| Espaço | Freio de mão |
| E (ou F) | Sair (só em baixa velocidade) |

### Geral

| Tecla | Ação |
|---|---|
| Tab | Soltar / prender o mouse |
| Esc | Sair do jogo |

## O que tem no jogo

### Garagem

São 6 carros, cada um com visual e desempenho próprios:

| Carro | Destaque |
|---|---|
| Sedan | Equilibrado |
| Esportivo | O mais rápido e ágil, mas frágil |
| Muscle | Muita potência, pouco controle |
| Picape | Lenta, mas aguenta muita pancada |
| SUV | Robusto e estável |
| Fusca | Pequeno, charmoso e o que melhor faz curva |

Cores: 10 cores sólidas, mais duas pinturas especiais:
- **Arco-íris:** a pintura troca de cor sem parar, com faixas coloridas nas laterais e no teto.
- **Vermelho e preto:** carroceria vermelha, com teto, faixas de corrida e saia pretos.

### Cidade

- Trânsito, pedestres, parques e prédios.
- **Missões de entrega:** pegue a encomenda no feixe amarelo e leve até o feixe verde antes de o tempo acabar.
- **Dinheiro e vida** espalhados pelas calçadas.
- **Polícia:** crimes aumentam o nível de procurado (estrelas). Viaturas perseguem e atiram em você. Se ficarem paradas ao seu lado, você é preso. Fique longe delas por um tempo para despistar.

### Praia (a leste) e deserto (ao sul)

- **Praia:** coqueiros, guarda-sóis, banhistas, quiosques e **ondas** que quebram na areia.
- **Deserto:** cactos, pedras, paredões de rocha, uma rodovia e um posto de gasolina.
- Os carros ficam mais lentos na areia.

### Mar

- **Nadar:** saia do carro e entre no mar. O **fôlego** gasta nadando e recupera em terra. Se acabar, você começa a se afogar.
- **Tubarões:** atacam quem estiver nadando, você ou o parceiro. Da areia dá para atirar neles.
- **Jet ski:** há 4 na beira da praia (pontos azul-claros no minimapa). Dá para subir até nadando. Ele é rápido na água e não sobe na areia.

### Parceiro

O mascote de blocos da abertura te acompanha o tempo todo:
- anda ao seu lado;
- entra no carro com você e vai na garupa do jet ski;
- nada junto com você.

Se um tubarão pegar ele, ele volta 15 segundos depois que você sair da água.

### Dia e noite

O jogo começa às **21:00**, de noite: estrelas, lua, janelas acesas, postes e faróis iluminando a rua. Cada hora do jogo dura 30 segundos, então o dia amanhece, passa e anoitece de novo. A hora aparece no canto superior esquerdo.

## HUD

- **Canto superior esquerdo:** relógio.
- **Canto superior direito:** dinheiro, vida, estrelas de procurado, fôlego e vida do parceiro.
- **Canto inferior direito:** velocidade e lataria do veículo.
- **Canto inferior esquerdo:** minimapa com polícia, objetivo, tubarões e jet skis.
