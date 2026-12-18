# Projeto Integrador 

## Equipe V32

**Nome da equipe:** VOLGA 32

**Turma:** Matutino

**Orientador:** Gustavo Lima

### Integrantes e áreas de atuação

| Integrante | Área principal | Responsabilidades |
|---|---|---|
| Miguel Gustavo | Piloto e calibração | Testes de dirigibilidade, calibração e operação |
| Matheus Castro | Mecânica | Chassi, direção, transmissão e montagem |
| William Henrique | Projeto e documentação | Arquitetura, desenhos, organização da documentação |
| Renner Rufino & Marcos Vinícius | Eletrônica e integração elétrica | Alimentação, drivers, motores, sensores e conexões |
| Lucas Vinícius | Software e controle | Comunicação, controle, sensores e automação |

> As áreas acima indicam a responsabilidade principal de cada integrante, mas o trabalho pode ser compartilhado entre a equipe.

---

## 1. Objetivo do projeto
O objetivo é construir um carro RC de 4 rodas, com chassi de plastico e 2 motores DC (3 a 6 V, redução 1:48, eixo duplo), para disputar uma corrida. Além disso, o projeto também prevê uma câmera (ESP32-CAM) que transmite imagem ao vivo, para que o piloto conduza o carro remotamente.

---

## 2. Conceito da solução

- **arquitetura de tração:** diferencial com dois motores, tração traseira e direção na dianteira;
- **direção:** Caixa de direção usando motor dc e haste de direção;
- **controlador principal:** Esp32Wroom-32;
- **driver de motores:** módulo ponte HL298N;
- **câmera embarcada:** ESPCAM ;
- **estratégia de alimentação:** Baterias lítio 3,6v;


## 3. Arquitetura geral

docs/arquitetura.md

Exemplo de organização:

```text
Volante da organização
        |
        | UDP
        v
      ESP32
        |
        +--> controle dos motores
        |
        +--> MQTT --> telemetria

Celular embarcado --> transmissão de vídeo
```

### Subsistemas

- **Mecânica:** Busca diminuir o peso o máximo possível e aumentar a potência ao mâximo, levando a decisões tecnicas como caixa de direção com servo e etc.
- **Eletrônica:** Faz as ligações que permite o funcionamento do carro, tem o foco em confiabilidade, com paramêtros estáveis e solda
- **Software:** **Subsistema usado para testes** Define a velocidade dos motores e envia os comandos e vídeo entre piloto e carro, a comunicação será por uma página html que o ESP32 gera na rede.
- **Comunicação:** Feita em MQTT, usando rede da organização para comunicar com computador, volante e pedais.
- **Alimentação:** Pilhas em série, para aumentar a velocidade nos motores

---

## 4. Estado atual do desenvolvimento

### Concluído

- [x] Definição da arquitetura geral
- [x] Projeto mecânico inicial
- [x] Diagrama elétrico inicial
- [x] Comunicação com o sistema da organização
- [x] Controle dos motores em bancada
- [x] Integração mecânica
- [x] Integração eletroeletrônica
- [x] Teste do veículo em movimento
- [x] Integração da câmera


### Em desenvolvimento

Documentação e preparação para avaliação final

### Pendências principais

---

## 5. Planejamento

O planejamento semanal da equipe está disponível em:

[`PLANEJAMENTO`](https://drive.google.com/file/d/1Y0SxABScqrYjX4L84Ook43v5jk25iF-7/view?usp=sharing)

[PROGRESSO.md](docs/PROGRESSO.md)

## 6. Documentação técnica

### Documentos disponíveis


- Projeto mecânico: [MECÂNICA.md](docs/MECÂNICA.md)
- Diagrama elétrico: [ELETRÔNICA.md](docs/ELETRÔNICA.md)
- Documentação do software: [SOFTWARE.md](docs/SOFTWARE.md)
- Lista de materiais: [COMPONENTES.md](docs/COMPONENTES.md)
- Registros de testes:[PROGRESSO.md](docs/PROGRESSO.md)

---


---

## 7. Comunicação com a organização

### Comandos

O carro recebe os comandos do volante e realiza os calculos para mandar os sinais para ponte h, modificando as variaveis (aceleração, freio, x, y etc.) de acordo com o comando 

### Telemetria

A telemetria permite monitorizar e transmitir, em tempo real, os dados recolhidos pelo ESP32 para o volante da organização através do protocolo MQTT, visualizando pelo monitor serial. Estas informações possibilitam acompanhar o estado e o funcionamento do sistema, permitindo à organização visualizar os dados recebidos e identificar eventuais anomalias. Desta forma, a telemetria contribui para um melhor controlo, acompanhamento e gestão do sistema.

---


---

## 8. Observações

