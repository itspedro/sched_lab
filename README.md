Este microbenchmark foi projetado para observar o efeito de políticas de
escalonamento e mecanismos de demotion sobre a fração de CPU recebida por
uma carga puramente CPU-bound. A carga utilizada cria duas threads
que executam laço de incremento contínuo e reportam, a cada segundo, a soma
de iterações por segundo (throughput). O executor repete cada
cenário em múltiplas rodadas e calcula média, desvio padrão e coeficiente de
variação.

O experimento foi executado em duas plataformas: macOS (kernel XNU) e Linux
(Arch Linux). Em ambos os sistemas, cada cenário teve duração de 10 segundos
e foi repetido em 3 rodadas, com objetivo exploratório. Assim, os
resultados devem ser interpretados como evidência inicial de comportamento,
não como inferência estatística conclusiva.

A equivalência experimental entre sistemas é limitada por diferenças de
interface e semântica de controle de prioridade. No Linux, afinidade de CPU
e políticas real-time são expostas diretamente no espaço de usuário (por
exemplo, `taskset` e `chrt`). No macOS, o mecanismo de demotion mais forte e
documentado para aplicações é a política de background/QoS via
`taskpolicy -c background`, sem equivalente direto com a mesma semântica no
Linux. Portanto, a comparação entre sistemas é feita por mecanismos
representativos de cada SO, e não como benchmark padronizado de desempenho
absoluto entre plataformas.

No macOS, os cenários avaliaram `nice/setpriority` (`0`, `+10`, `+19`) e o
modo background via `taskpolicy`. No Linux, além do cenário padrão
`SCHED_OTHER` (CFS), foi incluído um cenário `SCHED_RR` com `chrt -r 20`.
Quando aplicável, o benchmark foi fixado a um único núcleo no Linux para
reduzir variação por migração entre CPUs e tornar mais visível o efeito das
políticas.

Como ameaças à validade, permanecem fatores não controlados como frequência
dinâmica (turbo/boost), temperatura, carga de fundo e diferenças de toolchain
entre as máquinas.