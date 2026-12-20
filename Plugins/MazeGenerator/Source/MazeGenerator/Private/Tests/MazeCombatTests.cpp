/*
 * Copyright (c) 2026 Richard Leinfellner
 * SPDX-License-Identifier: MIT
 * See the LICENSE file in the project root for license terms.
 */

// Tests for how enemies, projectiles and pickups tell the player what they do, and how the player answers.

#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/World.h"
#include "GameFramework/WorldSettings.h"
#include "Components/SphereComponent.h"
#include "GameFramework/PlayerController.h"
#include "GameFramework/ProjectileMovementComponent.h"
#include "Player/MazeCharacter.h"
#include "LockAndKey/MazePickup.h"
#include "LockAndKey/MazeKey.h"
#include "Enemies/MazeEnemy.h"
#include "Enemies/MazeProjectile.h"
#include "Enemies/MazeEnemyStatusWidget.h"
#include "Components/StaticMeshComponent.h"
#include "Components/WidgetComponent.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Tests/MazeCombatTestTypes.h"
#include "Rooms/RoomLevelActor.h"
#include "LockAndKey/MazeDoor.h"
#include "Components/InstancedStaticMeshComponent.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
	const EAutomationTestFlags CombatTestFlags = EAutomationTestFlags::EditorContext | EAutomationTestFlags::ClientContext | EAutomationTestFlags::EngineFilter;

	struct FCombatWorld
	{
		UWorld* World = nullptr;
		UMazeCombatListener* Listener = nullptr;

		FCombatWorld()
		{
			World = UWorld::CreateWorld(EWorldType::Game, false);
			FWorldContext& Context = GEngine->CreateNewWorldContext(EWorldType::Game);
			Context.SetCurrentWorld(World);
			World->InitializeActorsForPlay(FURL());
			// Touching is only noticed once the game has begun.
			World->GetWorldSettings()->NotifyBeginPlay();
			Listener = NewObject<UMazeCombatListener>(World);
		}
		~FCombatWorld()
		{
			GEngine->DestroyWorldContext(World);
			World->DestroyWorld(false);
		}

		template <typename T>
		T* Make(const FVector& At = FVector::ZeroVector)
		{
			FActorSpawnParameters Parameters;
			Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			return World->SpawnActor<T>(T::StaticClass(), At, FRotator::ZeroRotator, Parameters);
		}
	};
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeCombatPlayerTest, "Maze.Combat.Player", CombatTestFlags)
bool FMazeCombatPlayerTest::RunTest(const FString&)
{
	FCombatWorld T;

	// The plain player: nothing overridden.
	AMazeCharacter* Plain = T.Make<AMazeCharacter>();
	Plain->bPrintMessages = false;
	Plain->OnHealthChanged.AddDynamic(T.Listener, &UMazeCombatListener::Health);
	Plain->OnDied.AddDynamic(T.Listener, &UMazeCombatListener::Died);
	Plain->OnCollected.AddDynamic(T.Listener, &UMazeCombatListener::Collected);
	TestEqual(TEXT("Health starts at 100"), Plain->Health, 100.f);
	TestEqual(TEXT("10 points of damage take 1 of health"), Plain->TakeHit(nullptr, 250.f, TEXT("Bite")), 25.f);
	TestEqual(TEXT("and the health is lower"), Plain->Health, 75.f);
	TestEqual(TEXT("A health bar can read it as a fraction"), Plain->GetHealthFraction(), 0.75f);
	TestEqual(TEXT("which is announced"), T.Listener->TakeHeard(), FString(TEXT("health:75:-25")));

	Plain->Defence = 100.f;
	TestEqual(TEXT("Defence comes off the damage first"), Plain->TakeHit(nullptr, 250.f, TEXT("Bite")), 15.f);
	Plain->Defence = 1000.f;
	TestEqual(TEXT("Defence can block all of it"), Plain->TakeHit(nullptr, 250.f, TEXT("Bite")), 0.f);
	TestEqual(TEXT("and then nothing changes"), Plain->Health, 60.f);
	Plain->Defence = 0.f;
	T.Listener->TakeHeard();

	Plain->DamagePerHealthPoint = 50.f;
	TestEqual(TEXT("The scale is a setting on the player"), Plain->TakeHit(nullptr, 250.f, TEXT("Bite")), 5.f);
	Plain->DamagePerHealthPoint = 10.f;
	TestEqual(TEXT("Damage above 1000 counts as 1000, and no more is lost than there is"), Plain->TakeHit(nullptr, 5000.f, TEXT("Crush")), 55.f);
	TestTrue(TEXT("At 0 the player has died"), Plain->IsDead() && Plain->Health == 0.f);
	TestTrue(TEXT("which is announced once"), T.Listener->TakeHeard().EndsWith(TEXT("health:0:-55 died")));
	TestEqual(TEXT("The dead take no more hits"), Plain->TakeHit(nullptr, 100.f, TEXT("Bite")), 0.f);
	TestEqual(TEXT("and cannot be healed"), Plain->Heal(10.f), 0.f);
	TestEqual(TEXT("so nothing more is heard"), T.Listener->TakeHeard(), FString());
	TestTrue(TEXT("Is Dead can be read"), Plain->bIsDead);

	// Dead means no walking, but looking is left alone.
	TestFalse(TEXT("A dead player cannot move"), Plain->CanMove());
	Plain->Walk(FVector::ForwardVector, 1.f);
	TestTrue(TEXT("so walking does nothing"), Plain->ConsumeMovementInputVector().IsNearlyZero());
	Plain->OnRevived.AddDynamic(T.Listener, &UMazeCombatListener::Revived);
	Plain->Revive(40.f);
	TestTrue(TEXT("Revive brings the player back"), !Plain->IsDead() && !Plain->bIsDead && Plain->Health == 40.f);
	TestEqual(TEXT("which is announced"), T.Listener->TakeHeard(), FString(TEXT("health:40:40 revived")));
	TestTrue(TEXT("A living player can move"), Plain->CanMove());
	Plain->Walk(FVector::ForwardVector, 1.f);
	TestTrue(TEXT("so walking works again"), Plain->ConsumeMovementInputVector().Equals(FVector::ForwardVector));
	Plain->SetHealth(0.f);
	TestTrue(TEXT("Setting Health to 0 kills as well"), Plain->IsDead());
	TestEqual(TEXT("and says so"), T.Listener->TakeHeard(), FString(TEXT("health:0:-40 died")));
	Plain->SetHealth(50.f);
	TestTrue(TEXT("Set Health does not bring the dead back"), Plain->IsDead() && Plain->Health == 0.f);
	Plain->Revive();
	TestTrue(TEXT("Revive with no number gives back the health the game started with"), !Plain->IsDead() && Plain->Health == 100.f);
	Plain->SetHealth(40.f);
	T.Listener->TakeHeard();

	// The rule for moving can be changed, as a Blueprint child would.
	AMazeTestPlayer* Ghost = T.Make<AMazeTestPlayer>(FVector(0, 0, 9000));
	Ghost->bMoveWhenDead = true;
	Ghost->SetHealth(0.f);
	TestTrue(TEXT("A player that overrides Can Move may walk when dead"), Ghost->IsDead() && Ghost->CanMove());
	Ghost->Walk(FVector::RightVector, 1.f);
	TestTrue(TEXT("and does"), Ghost->ConsumeMovementInputVector().Equals(FVector::RightVector));
	Ghost->Destroy();

	// Healing.
	TestEqual(TEXT("Heal gives health back"), Plain->Heal(30.f), 30.f);
	TestEqual(TEXT("and health may go above 100"), Plain->Heal(100.f), 100.f);
	TestEqual(TEXT("to here"), Plain->Health, 170.f);
	Plain->MaxHealth = 200.f;
	TestEqual(TEXT("unless Max Health says where to stop"), Plain->Heal(100.f), 30.f);
	TestEqual(TEXT("A negative amount does nothing"), Plain->Heal(-5.f), 0.f);

	// A pickup tells the player about itself.
	T.Listener->TakeHeard();
	AMazePickup* Coin = T.Make<AMazePickup>();
	TestEqual(TEXT("A pickup with no name uses its class name"), Coin->GetPickupName(), FString(TEXT("MazePickup")));
	Coin->PickupName = TEXT("Coin");
	TestEqual(TEXT("or the name it is given"), Coin->GetPickupName(), FString(TEXT("Coin")));
	TestTrue(TEXT("The pickup is collected"), Coin->PickUp(Plain));
	TestEqual(TEXT("and the player was told"), T.Listener->TakeHeard(), FString(TEXT("collected")));

	// A player that overrides the events, as a Blueprint child would.
	AMazeTestPlayer* Hero = T.Make<AMazeTestPlayer>();
	AMazePickup* Gem = T.Make<AMazePickup>();
	Gem->PickupName = TEXT("Gem");
	Gem->Value = 50;
	Gem->SpecialPower = TEXT("Double jump");
	Gem->PickUp(Hero);
	TestEqual(TEXT("The player's own Collect gets the pickup's fields"), Hero->TakeTold(), FString(TEXT("collect:Gem:50:Double jump")));

	AMazeKey* Key = T.Make<AMazeKey>();
	Key->PickUp(Hero);
	TestTrue(TEXT("A key is a pickup too, so the player is told about it the same way"), Hero->TakeTold().StartsWith(TEXT("collect:MazeKey")));

	// A pickup that decides for itself what it does.
	Hero->Health = 50.f;
	AMazeTestPotion* Potion = T.Make<AMazeTestPotion>();
	Potion->Value = 20;
	Potion->PickUp(Hero);
	TestEqual(TEXT("A potion heals instead of being collected"), Hero->TakeTold(), FString(TEXT("healed:20")));
	TestEqual(TEXT("and the health went up"), Hero->Health, 70.f);

	// Something that is not a Maze Character can still pick things up.
	AActor* Other = T.Make<AActor>();
	TestTrue(TEXT("Anything can pick up a pickup"), T.Make<AMazePickup>()->PickUp(Other));
	return true;
}

// ---------------------------------------------------------------------------------------------------------

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeCombatEnemyTest, "Maze.Combat.Enemy", CombatTestFlags)
bool FMazeCombatEnemyTest::RunTest(const FString&)
{
	FCombatWorld T;
	AMazeTestPlayer* Hero = T.Make<AMazeTestPlayer>(FVector(0, 0, 200));
	APlayerController* Controller = T.World->SpawnActor<APlayerController>();
	Controller->Possess(Hero);
	TestTrue(TEXT("The player is controlled by a player"), Hero->GetController() == Controller);

	AMazeEnemy* Rat = T.Make<AMazeEnemy>(FVector(2000, 0, 200));
	Rat->OnAttacked.AddDynamic(T.Listener, &UMazeCombatListener::Attacked);
	TestTrue(TEXT("An enemy is a Character"), Rat->IsA<ACharacter>());
	TestNull(TEXT("Far apart, nothing is touched"), Rat->GetTouchedTarget());

	// The enemy tells the player what it inflicts.
	Rat->AttackPower = 300.f;
	Rat->AttackDescription = TEXT("Bite");
	TestEqual(TEXT("Attack returns the health lost"), Rat->Attack(Hero), 30.f);
	TestEqual(TEXT("The player was told the enemy's own numbers"), Hero->TakeTold(), FString(TEXT("hit:Bite:300:0:30")));
	TestEqual(TEXT("and the enemy announces the attack"), T.Listener->TakeHeard(), FString(TEXT("attacked:30")));

	// A different enemy needs nothing new from the player.
	AMazeEnemy* Ogre = T.Make<AMazeEnemy>(FVector(-2000, 0, 200));
	Ogre->AttackPower = 800.f;
	Ogre->AttackDescription = TEXT("Club");
	Hero->Shield = 500.f;
	TestEqual(TEXT("The player's own Defend is asked"), Ogre->Attack(Hero), 30.f);
	TestEqual(TEXT("and what it blocked is reported"), Hero->TakeTold(), FString(TEXT("hit:Club:800:500:30")));
	TestEqual(TEXT("Attacking nobody does nothing"), Ogre->Attack(nullptr), 0.f);
	Hero->Shield = 0.f;

	// Timers only move once per frame, and a new timer starts counting on the frame after it was set.
	const auto PassTime = [&T](float Seconds)
	{
		++GFrameCounter;
		T.World->GetTimerManager().Tick(0.f);
		++GFrameCounter;
		T.World->GetTimerManager().Tick(Seconds);
	};

	// Touching.
	Hero->Health = 100.f;
	Rat->AttackCooldown = 0.5f;
	Rat->SetActorLocation(Hero->GetActorLocation() + FVector(90, 0, 0));
	TestTrue(TEXT("Moved next to the player, it is touching"), Rat->GetTouchedTarget() == Hero);
	TestEqual(TEXT("and it attacked by itself"), Hero->TakeTold(), FString(TEXT("hit:Bite:300:0:30")));
	Rat->SetActorLocation(Hero->GetActorLocation() + FVector(95, 0, 0));
	TestEqual(TEXT("but not again before the cooldown"), Hero->TakeTold(), FString());
	PassTime(0.6f);
	TestEqual(TEXT("After the cooldown it attacks again while still touching"), Hero->TakeTold(), FString(TEXT("hit:Bite:300:0:30")));
	Rat->SetActorLocation(FVector(2000, 0, 200));
	PassTime(0.6f);
	TestEqual(TEXT("Moved away, it stops"), Hero->TakeTold(), FString());

	Rat->bAttackOnTouch = false;
	Rat->SetActorLocation(Hero->GetActorLocation() + FVector(90, 0, 0));
	TestEqual(TEXT("With Attack On Touch off, touching does nothing"), Hero->TakeTold(), FString());
	Rat->SetActorLocation(FVector(2000, 0, 200));
	Rat->bAttackOnTouch = true;

	// Only players, unless told otherwise.
	AMazeTestPlayer* Bystander = T.Make<AMazeTestPlayer>(FVector(0, 3000, 200));
	Rat->SetActorLocation(Bystander->GetActorLocation() + FVector(90, 0, 0));
	TestTrue(TEXT("A character no player controls is left alone"), Rat->GetTouchedTarget() == nullptr && Bystander->TakeTold().IsEmpty());
	Rat->bOnlyAttackPlayers = false;
	TestTrue(TEXT("unless Only Attack Players is off"), Rat->GetTouchedTarget() == Bystander);
	Rat->bOnlyAttackPlayers = true;
	Rat->SetActorLocation(FVector(2000, 0, 200));

	// Projectiles.
	TestTrue(TEXT("An enemy has a projectile to fire"), Rat->ProjectileClass == AMazeProjectile::StaticClass());
	T.Listener->TakeHeard();
	AMazeProjectile* Missile = Rat->Fire(Hero);
	TestNotNull(TEXT("Fire makes a projectile"), Missile);
	if (Missile)
	{
		Missile->OnHitCharacter.AddDynamic(T.Listener, &UMazeCombatListener::Landed);
		const FVector Aim = (Hero->GetActorLocation() - Rat->GetActorLocation()).GetSafeNormal2D();
		TestTrue(TEXT("It starts just in front of the enemy"), FVector::Dist2D(Missile->GetActorLocation(), Rat->GetActorLocation()) < 100.0);
		TestTrue(TEXT("pointing at the target"), FVector::DotProduct(Missile->GetActorForwardVector().GetSafeNormal2D(), Aim) > 0.99);
		TestTrue(TEXT("and belongs to the enemy"), Missile->GetOwner() == Rat && Missile->GetInstigator() == Rat);
		const UProjectileMovementComponent* Movement = Missile->FindComponentByClass<UProjectileMovementComponent>();
		TestTrue(TEXT("It flies straight, without falling"), Movement && Movement->ProjectileGravityScale == 0.f);

		Missile->Damage = 400.f;
		Missile->Description = TEXT("Fireball");
		Hero->Health = 100.f;
		Missile->SetActorLocation(Hero->GetActorLocation());
		TestEqual(TEXT("Reaching the player, it tells the player its own numbers"), Hero->TakeTold(), FString(TEXT("hit:Fireball:400:0:40")));
		TestEqual(TEXT("and says it landed"), T.Listener->TakeHeard(), FString(TEXT("landed")));
		TestTrue(TEXT("then it is gone"), !IsValid(Missile) || Missile->IsActorBeingDestroyed());
	}

	// A projectile never hits whoever fired it, nor a character no player controls.
	AMazeProjectile* Stray = Rat->Fire(nullptr);
	if (Stray)
	{
		TestTrue(TEXT("With no target it goes straight ahead"), FVector::DotProduct(Stray->GetActorForwardVector(), Rat->GetActorForwardVector()) > 0.99);
		Stray->SetActorLocation(Bystander->GetActorLocation());
		TestTrue(TEXT("It passes a character no player controls"), IsValid(Stray) && Bystander->TakeTold().IsEmpty());
		Stray->bOnlyHitPlayers = false;
		Stray->SetActorLocation(FVector(0, 0, 5000));
		Stray->SetActorLocation(Bystander->GetActorLocation());
		TestEqual(TEXT("unless Only Hit Players is off"), Bystander->TakeTold(), FString(TEXT("hit:Missile:100:0:10")));
	}
	Rat->ProjectileClass = nullptr;
	TestNull(TEXT("With no Projectile Class, Fire makes nothing"), Rat->Fire(Hero));

	// An enemy can be hit too, and looks after its own health.
	AMazeEnemy* Bat = T.Make<AMazeEnemy>(FVector(0, -3000, 200));
	Bat->bPrintMessages = false;
	Bat->OnHealthChanged.AddDynamic(T.Listener, &UMazeCombatListener::EnemyHealth);
	Bat->OnDied.AddDynamic(T.Listener, &UMazeCombatListener::EnemyDied);
	T.Listener->TakeHeard();
	TestEqual(TEXT("An enemy with no name uses its class name"), Bat->GetEnemyName(), FString(TEXT("MazeEnemy")));
	Bat->EnemyName = TEXT("Bat");
	TestEqual(TEXT("or the name it is given"), Bat->GetEnemyName(), FString(TEXT("Bat")));
	TestTrue(TEXT("It starts with full health"), Bat->Health == 100.f && Bat->GetHealthFraction() == 1.f);
	TestEqual(TEXT("A hit takes health the same way as the player's"), Bat->TakeHit(Hero, 400.f, TEXT("Sword")), 40.f);
	TestEqual(TEXT("The bar shows what is left"), Bat->GetHealthFraction(), 0.6f);
	Bat->Defence = 300.f;
	TestEqual(TEXT("Its Defence blocks part of a hit"), Bat->TakeHit(Hero, 400.f, TEXT("Sword")), 10.f);
	Bat->Defence = 0.f;
	TestEqual(TEXT("Heal gives health back"), Bat->Heal(20.f), 20.f);
	TestEqual(TEXT("but never above Max Health"), Bat->Heal(500.f), 30.f);
	TestEqual(TEXT("Each change is announced"), T.Listener->TakeHeard(), FString(TEXT("enemyhealth:60:-40 enemyhealth:50:-10 enemyhealth:70:20 enemyhealth:100:30")));
	Bat->bDestroyWhenDead = false;
	TestEqual(TEXT("A hit takes no more than there is"), Bat->TakeHit(Hero, 1000.f, TEXT("Sword")), 100.f);
	TestTrue(TEXT("At 0 it has died"), Bat->IsDead() && Bat->GetHealthFraction() == 0.f);
	TestEqual(TEXT("which is announced"), T.Listener->TakeHeard(), FString(TEXT("enemyhealth:0:-100 enemydied")));
	TestTrue(TEXT("With Destroy When Dead off it stays"), IsValid(Bat) && !Bat->IsActorBeingDestroyed());
	TestEqual(TEXT("A dead enemy takes no more hits"), Bat->TakeHit(Hero, 100.f, TEXT("Sword")), 0.f);
	TestEqual(TEXT("cannot attack"), Bat->Attack(Hero), 0.f);
	TestNull(TEXT("and cannot fire"), Bat->Fire(Hero));
	AMazeEnemy* Moth = T.Make<AMazeEnemy>(FVector(0, -4000, 200));
	Moth->bPrintMessages = false;
	Moth->TakeHit(Hero, 1000.f, TEXT("Sword"));
	TestTrue(TEXT("Usually a dead enemy is removed"), !IsValid(Moth) || Moth->IsActorBeingDestroyed());

	// What it looks like.
	TArray<UStaticMeshComponent*> Parts;
	Rat->GetComponents(Parts);
	TestEqual(TEXT("The plain body is a cylinder and two balls"), Parts.Num(), 3);
	bool bRed = Parts.Num() == 3;
	for (const UStaticMeshComponent* Part : Parts)
	{
		FLinearColor Colour = FLinearColor::Black;
		const UMaterialInstanceDynamic* Paint = Cast<UMaterialInstanceDynamic>(Part->GetMaterial(0));
		bRed &= Part->IsVisible() && Part->GetStaticMesh() && Paint && Paint->GetVectorParameterValue(FName(TEXT("Color")), Colour) && Colour.Equals(Rat->BodyColor);
	}
	TestTrue(TEXT("and it is red"), bRed && Rat->BodyColor.R > 0.8f && Rat->BodyColor.G < 0.1f);
	Rat->bShowDefaultBody = false;
	Rat->RefreshLook();
	TestTrue(TEXT("It can be hidden once the enemy has a mesh of its own"), Parts.Num() == 3 && !Parts[0]->IsVisible());
	const UWidgetComponent* Sign = Rat->FindComponentByClass<UWidgetComponent>();
	TestTrue(TEXT("A sign for the name and health bar floats above it"), Sign && Sign->GetRelativeLocation().Z > 88.0 && Sign->GetWidgetClass() == UMazeEnemyStatusWidget::StaticClass());
	UMazeEnemyStatusWidget* Bar = NewObject<UMazeEnemyStatusWidget>(T.World);
	Bar->Fraction = 1.f;
	TestTrue(TEXT("The bar is one colour when full"), Bar->GetBarColor().Equals(Bar->FullColor));
	Bar->Fraction = 0.f;
	TestTrue(TEXT("and another when empty"), Bar->GetBarColor().Equals(Bar->EmptyColor));

	// The dead are left alone.
	Hero->TakeHit(nullptr, 1000.f, TEXT("End"));
	Hero->TakeHit(nullptr, 1000.f, TEXT("End"));
	TestTrue(TEXT("The player died"), Hero->IsDead() && Hero->TakeTold().EndsWith(TEXT("died")));
	Rat->SetActorLocation(Hero->GetActorLocation() + FVector(90, 0, 0));
	TestTrue(TEXT("A dead player is not attacked"), Rat->GetTouchedTarget() == nullptr && Hero->TakeTold().IsEmpty());
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// The door mover: swinging, sliding and shrinking a door, and saying when it has finished.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeDoorMoverTest, "Maze.Door.Mover", CombatTestFlags)
bool FMazeDoorMoverTest::RunTest(const FString&)
{
	FCombatWorld T;
	AMazeTestDoor* Door = T.Make<AMazeTestDoor>();
	if (!TestNotNull(TEXT("door"), Door))
	{
		return false;
	}
	// A door 25 thick, 100 wide and 220 high, standing on the floor, as the level would leave it.
	TestTrue(TEXT("door fitted"), ARoomLevelActor::FitDoorToOpening(Door, FVector(25.0, 100.0, 220.0)));
	const FBox ClosedBox(FVector(-12.5, -50.0, 0.0), FVector(12.5, 50.0, 220.0));
	const auto BoxIs = [Door](const FVector& Min, const FVector& Max)
	{
		const FBox Box = Door->GetPanelBox();
		return Box.Min.Equals(Min, 0.6) && Box.Max.Equals(Max, 0.6);
	};
	TestTrue(TEXT("starts as fitted"), BoxIs(ClosedBox.Min, ClosedBox.Max));
	TestTrue(TEXT("the panel itself was stretched, not what it hangs on"), Door->Panel->GetAttachParent()->GetRelativeScale3D().Equals(FVector::OneVector));

	UMazeDoorMoverComponent* Mover = NewObject<UMazeDoorMoverComponent>(Door);
	Mover->SetupAttachment(Door->Panel);
	Mover->RegisterComponent();
	Mover->OnOpened.AddDynamic(T.Listener, &UMazeCombatListener::DoorOpened);
	Mover->OnClosed.AddDynamic(T.Listener, &UMazeCombatListener::DoorClosed);
	Mover->bSmooth = false;
	Mover->bFollowLock = false;
	const auto Tick = [Mover](float Seconds) { Mover->TickComponent(Seconds, LEVELTICK_All, nullptr); };

	TestEqual(TEXT("moves what it hangs under"), Mover->GetDoor(), static_cast<USceneComponent*>(Door->Panel));
	Tick(0.1f);
	TestTrue(TEXT("starts closed"), Mover->IsClosed() && !Mover->IsOpen() && !Mover->IsMoving());

	// Rotate: a quarter turn round the left edge swings the door into the room.
	Mover->Open();
	TestTrue(TEXT("opening"), Mover->IsMoving());
	Tick(0.5f);
	TestTrue(TEXT("half way"), FMath::IsNearlyEqual(Mover->GetOpenAmount(), 0.5f) && !Mover->IsOpen() && !Mover->IsClosed());
	TestEqual(TEXT("nothing said yet"), T.Listener->TakeHeard(), FString());
	Tick(0.6f);
	TestTrue(TEXT("open"), Mover->IsOpen() && !Mover->IsMoving());
	TestEqual(TEXT("says it opened, once"), T.Listener->TakeHeard(), FString(TEXT("opened")));
	TestTrue(TEXT("swung round its left edge"), BoxIs(FVector(-100.0, -62.5, 0.0), FVector(0.0, -37.5, 220.0)));
	TestTrue(TEXT("still blocks when open"), Door->Panel->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	Mover->Open();
	Tick(1.f);
	TestEqual(TEXT("opening an open door says nothing"), T.Listener->TakeHeard(), FString());
	Mover->Close();
	Tick(2.f);
	TestTrue(TEXT("closed"), Mover->IsClosed() && !Mover->IsMoving());
	TestEqual(TEXT("says it closed"), T.Listener->TakeHeard(), FString(TEXT("closed")));
	TestTrue(TEXT("back where it was"), BoxIs(ClosedBox.Min, ClosedBox.Max));

	// Changing its mind half way.
	Mover->Toggle();
	Tick(0.5f);
	Mover->Toggle();
	TestTrue(TEXT("turned back"), Mover->IsMoving());
	Tick(1.f);
	TestTrue(TEXT("closed again"), Mover->IsClosed());
	TestEqual(TEXT("only the close is announced"), T.Listener->TakeHeard(), FString(TEXT("closed")));

	// A hinge placed by hand: the mover sits on the door's right edge, and a minus angle swings the other way.
	Mover->Hinge = EMazeDoorSide::ThisComponent;
	Mover->SetRelativeLocation(FVector(0.0, 50.0, 0.0));
	Mover->Angle = -90.f;
	Mover->SetOpenAmount(1.f);
	TestTrue(TEXT("swung round the mover"), BoxIs(FVector(-100.0, 37.5, 0.0), FVector(0.0, 62.5, 220.0)));
	TestEqual(TEXT("jumping says nothing"), T.Listener->TakeHeard(), FString());
	Mover->SetOpenAmount(0.f);

	// A garage door: round the top edge, across the doorway.
	Mover->Hinge = EMazeDoorSide::Top;
	Mover->Axis = EMazeDoorAxis::Y;
	Mover->Angle = 90.f;
	Mover->bNoCollisionWhenOpen = true;
	Mover->SetOpenAmount(1.f);
	TestTrue(TEXT("lifted flat under the top of the doorway"), FMath::IsNearlyEqual(Door->GetPanelBox().GetSize().Z, 25.0, 0.6) && FMath::IsNearlyEqual(Door->GetPanelBox().GetSize().X, 220.0, 0.6));
	TestTrue(TEXT("no collision when open, if asked"), Door->Panel->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	Mover->SetOpenAmount(0.f);
	TestTrue(TEXT("collision comes back"), Door->Panel->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	Mover->bNoCollisionWhenOpen = false;

	// Slide: by its own size when no distance is given, or by the distance.
	Mover->Mode = EMazeDoorMode::Slide;
	Mover->Direction = EMazeDoorDirection::Up;
	Mover->SetOpenAmount(1.f);
	TestTrue(TEXT("slid up by its own height"), BoxIs(FVector(-12.5, -50.0, 220.0), FVector(12.5, 50.0, 440.0)));
	Mover->SetOpenAmount(0.f);
	Mover->Direction = EMazeDoorDirection::Left;
	Mover->Distance = 30.f;
	Mover->SetOpenAmount(1.f);
	TestTrue(TEXT("slid left by the distance"), BoxIs(FVector(-12.5, -80.0, 0.0), FVector(12.5, 20.0, 220.0)));
	Mover->SetOpenAmount(0.f);
	Mover->Direction = EMazeDoorDirection::Down;
	Mover->Distance = 0.f;
	Mover->Duration = 0.f;
	Mover->Open();
	TestTrue(TEXT("no duration is instant"), Mover->IsOpen() && !Mover->IsMoving() && BoxIs(FVector(-12.5, -50.0, -220.0), FVector(12.5, 50.0, 0.0)));
	Mover->Close();
	TestEqual(TEXT("instant moves still announce"), T.Listener->TakeHeard(), FString(TEXT("opened closed")));
	Mover->Duration = 1.f;

	// Scale: shrinks towards the floor, and is gone when open.
	Mover->Mode = EMazeDoorMode::Scale;
	Mover->ShrinkTowards = EMazeDoorSide::Bottom;
	Mover->SetOpenAmount(0.5f);
	TestTrue(TEXT("half height, still on the floor"), BoxIs(FVector(-12.5, -50.0, 0.0), FVector(12.5, 50.0, 110.1)));
	Mover->SetOpenAmount(1.f);
	TestTrue(TEXT("shrunk away"), Door->GetPanelBox().GetSize().Z < 1.0);
	TestTrue(TEXT("a door that is gone is hidden and does not block"), !Door->Panel->IsVisible() && Door->Panel->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	Mover->SetOpenAmount(0.f);
	TestTrue(TEXT("comes back whole"), BoxIs(ClosedBox.Min, ClosedBox.Max) && Door->Panel->IsVisible() && Door->Panel->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	Mover->bShrinkZ = false;
	Mover->bShrinkY = true;
	Mover->ShrinkTowards = EMazeDoorSide::Centre;
	Mover->SetOpenAmount(0.5f);
	TestTrue(TEXT("half width, round the middle"), BoxIs(FVector(-12.5, -25.0, 0.0), FVector(12.5, 25.0, 220.0)));
	Mover->SetOpenAmount(0.f);

	// On a Maze Lock it follows the lock with nothing wired up.
	Mover->bFollowLock = true;
	Mover->Duration = 0.f;
	Door->ForceUnlock();
	TestTrue(TEXT("opens when unlocked"), Mover->IsOpen());
	Door->Relock();
	TestTrue(TEXT("closes when locked"), Mover->IsClosed());
	TestEqual(TEXT("and says so"), T.Listener->TakeHeard(), FString(TEXT("opened closed")));
	Mover->bFollowLock = false;
	Door->ForceUnlock();
	TestTrue(TEXT("ignores the lock when told to"), Mover->IsClosed());

	// Start Open, and a smooth move.
	AMazeTestDoor* Second = T.Make<AMazeTestDoor>(FVector(1000.0, 0.0, 0.0));
	ARoomLevelActor::FitDoorToOpening(Second, FVector(25.0, 100.0, 220.0));
	UMazeDoorMoverComponent* Slider = NewObject<UMazeDoorMoverComponent>(Second);
	Slider->SetupAttachment(Second->Panel);
	Slider->Mode = EMazeDoorMode::Slide;
	Slider->bFollowLock = false;
	Slider->bStartOpen = true;
	Slider->RegisterComponent();
	Slider->TickComponent(0.1f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("starts open"), Slider->IsOpen() && FMath::IsNearlyEqual(Second->GetPanelBox().Min.Z, 220.0, 0.6));
	Slider->Close();
	Slider->TickComponent(0.25f, LEVELTICK_All, nullptr);
	TestTrue(TEXT("a smooth move starts slowly"), Second->GetPanelBox().Min.Z > 220.0 * 0.8 && Second->GetPanelBox().Min.Z < 220.0);

	// It says when it sets off, once per change of direction. The slider is part way through closing here.
	T.Listener->TakeHeard();
	Slider->OnStartedOpening.AddDynamic(T.Listener, &UMazeCombatListener::DoorOpening);
	Slider->OnStartedClosing.AddDynamic(T.Listener, &UMazeCombatListener::DoorClosing);
	Slider->OnOpened.AddDynamic(T.Listener, &UMazeCombatListener::DoorOpened);
	Slider->Close();
	TestEqual(TEXT("already closing: nothing new to say"), T.Listener->TakeHeard(), FString());
	Slider->Open();
	TestEqual(TEXT("turning round says it is opening"), T.Listener->TakeHeard(), FString(TEXT("opening")));
	Slider->Open();
	Slider->TickComponent(5.f, LEVELTICK_All, nullptr);
	TestEqual(TEXT("then that it opened"), T.Listener->TakeHeard(), FString(TEXT("opened")));
	Slider->Open();
	TestEqual(TEXT("an open door does not start opening"), T.Listener->TakeHeard(), FString());
	Slider->Duration = 0.f;
	Slider->Close();
	Slider->Open();
	TestEqual(TEXT("instant moves say they started first"), T.Listener->TakeHeard(), FString(TEXT("closing opening opened")));

	// With nothing above it, it does nothing and does not fall over.
	UMazeDoorMoverComponent* Loose = NewObject<UMazeDoorMoverComponent>(Second);
	Loose->Duration = 0.f;
	Loose->Open();
	TestTrue(TEXT("a mover with no door is harmless"), Loose->GetDoor() == nullptr && Loose->IsOpen());
	return true;
}

// ---------------------------------------------------------------------------------------------------------
// The ready-made door: laid out from its settings, sized to a doorway without stretching, and opened by its lock.

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FMazeReadyMadeDoorTest, "Maze.Door.ReadyMade", CombatTestFlags)
bool FMazeReadyMadeDoorTest::RunTest(const FString&)
{
	FCombatWorld T;
	AMazeDoor* Door = T.Make<AMazeDoor>();
	if (!TestNotNull(TEXT("door"), Door))
	{
		return false;
	}
	const auto Parts = [Door](const TCHAR* Name) { return FindObject<UInstancedStaticMeshComponent>(Door, Name); };
	UStaticMeshComponent* Glass = FindObject<UStaticMeshComponent>(Door, TEXT("Glass"));
	if (!TestTrue(TEXT("has its parts"), Parts(TEXT("FrameParts")) && Parts(TEXT("HingeParts")) && Parts(TEXT("LeafParts")) && Parts(TEXT("MetalParts")) && Glass && Door->GetLeaf() && Door->GetMover()))
	{
		return false;
	}
	// The whole door, and the part that swings, in the door's own space.
	const auto BoxOf = [Door](const UPrimitiveComponent* Component)
	{
		return Component->CalcBounds(Component->GetComponentTransform().GetRelativeTransform(Door->GetActorTransform())).GetBox();
	};

	// As made: 100 wide, 220 high, in a wall 25 thick.
	TestEqual(TEXT("two posts and a top bar"), Parts(TEXT("FrameParts"))->GetInstanceCount(), 3);
	TestEqual(TEXT("four hinges"), Parts(TEXT("HingeParts"))->GetInstanceCount(), 4);
	TestEqual(TEXT("four panels and four pieces of trim round the window"), Parts(TEXT("LeafParts"))->GetInstanceCount(), 8);
	TestEqual(TEXT("bottom plate, handle plate and two levers"), Parts(TEXT("MetalParts"))->GetInstanceCount(), 4);
	FBox Frame = BoxOf(Parts(TEXT("FrameParts")));
	TestTrue(TEXT("frame fills the opening"), Frame.Min.Equals(FVector(-12.5, -50.0, 0.0), 0.1) && Frame.Max.Equals(FVector(12.5, 50.0, 220.0), 0.1));
	FBox Leaf = BoxOf(Parts(TEXT("LeafParts")));
	TestTrue(TEXT("door fills the frame"), FMath::IsNearlyEqual(Leaf.Min.Y, -45.0, 0.1) && FMath::IsNearlyEqual(Leaf.Max.Y, 45.0, 0.1) && FMath::IsNearlyEqual(Leaf.Max.Z, 215.0, 0.1) && Leaf.Min.Z < 1.0);
	FBox Pane = BoxOf(Glass);
	TestTrue(TEXT("pane sits in the window"), Pane.Min.Equals(FVector(-0.5, -22.5, 140.0), 0.1) && Pane.Max.Equals(FVector(0.5, 22.5, 185.0), 0.1));
	TestTrue(TEXT("no glass material: the pane is not drawn but still blocks"), !Glass->IsVisible() && Glass->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	TestTrue(TEXT("handle is on the side away from the hinges"), BoxOf(Parts(TEXT("MetalParts"))).Max.X > 5.0 && Door->GetMover()->Hinge == EMazeDoorSide::Left);
	TestTrue(TEXT("swings into the room"), Door->GetMover()->Angle == 90.f && Door->GetMover()->GetDoor() == Door->GetLeaf());

	// A Room Level sizes it: laid out again, not stretched.
	TestTrue(TEXT("fitted"), ARoomLevelActor::FitDoorToOpening(Door, FVector(30.0, 200.0, 250.0)));
	TestTrue(TEXT("took the size"), Door->DoorWidth == 200.f && Door->DoorHeight == 250.f && Door->FrameDepth == 30.f);
	Frame = BoxOf(Parts(TEXT("FrameParts")));
	TestTrue(TEXT("frame fills the new opening"), Frame.Min.Equals(FVector(-15.0, -100.0, 0.0), 0.1) && Frame.Max.Equals(FVector(15.0, 100.0, 250.0), 0.1));
	TestTrue(TEXT("nothing was stretched"), Parts(TEXT("LeafParts"))->GetComponentScale().Equals(FVector::OneVector) && Door->GetLeaf()->GetComponentScale().Equals(FVector::OneVector));
	Pane = BoxOf(Glass);
	TestTrue(TEXT("window keeps its size"), FMath::IsNearlyEqual(Pane.GetSize().Y, 45.0, 0.1) && FMath::IsNearlyEqual(Pane.GetSize().Z, 45.0, 0.1));
	Door->SetOpeningSize(FVector(0.0, 0.0, 0.0));
	TestTrue(TEXT("a size of nothing changes nothing"), Door->DoorWidth == 200.f && Door->DoorHeight == 250.f);

	// Settings.
	Door->GlassMaterial = LoadObject<UMaterialInterface>(nullptr, TEXT("/Engine/BasicShapes/BasicShapeMaterial.BasicShapeMaterial"));
	Door->bGlassBlocks = false;
	Door->RebuildDoor();
	TestTrue(TEXT("with a material the pane is drawn"), Glass->IsVisible() && Glass->GetMaterial(0) == Door->GlassMaterial);
	TestTrue(TEXT("glass can be told not to block"), Glass->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	Door->bWindow = false;
	Door->RebuildDoor();
	TestEqual(TEXT("no window: one panel"), Parts(TEXT("LeafParts"))->GetInstanceCount(), 1);
	TestTrue(TEXT("no window: no pane"), !Glass->IsVisible());
	Door->bWindow = true;
	Door->WindowWidth = 5000.f;
	Door->WindowHeight = 5000.f;
	Door->RebuildDoor();
	Pane = BoxOf(Glass);
	Leaf = BoxOf(Parts(TEXT("LeafParts")));
	TestTrue(TEXT("a window too big is kept inside the door"), Pane.Min.Y > Leaf.Min.Y && Pane.Max.Y < Leaf.Max.Y && Pane.Max.Z < Leaf.Max.Z);
	Door->FrameWidth = 0.f;
	Door->RebuildDoor();
	TestEqual(TEXT("no frame"), Parts(TEXT("FrameParts"))->GetInstanceCount(), 0);
	Door->bHingeOnLeft = false;
	Door->RebuildDoor();
	TestTrue(TEXT("hinges on the right still swing into the room"), Door->GetMover()->Hinge == EMazeDoorSide::Right && Door->GetMover()->Angle == -90.f);
	Door->bOpensIntoRoom = false;
	Door->RebuildDoor();
	TestTrue(TEXT("or out of it"), Door->GetMover()->Angle == 90.f);

	// It is a lock: unlocking swings the door, with nothing wired up.
	Door->GetMover()->Duration = 0.f;
	Door->GetSecondMover()->Duration = 0.f;
	TestTrue(TEXT("starts locked and shut"), Door->IsLocked() && Door->GetMover()->IsClosed());
	Door->ForceUnlock();
	TestTrue(TEXT("unlocking opens it"), Door->GetMover()->IsOpen());
	TestTrue(TEXT("the door turned a quarter turn"), FMath::IsNearlyEqual(FMath::Abs(Door->GetLeaf()->GetRelativeRotation().Yaw), 90.0, 0.1));
	TestTrue(TEXT("the frame stayed put"), Parts(TEXT("FrameParts"))->GetRelativeRotation().IsNearlyZero());
	Door->Relock();
	TestTrue(TEXT("locking shuts it"), Door->GetMover()->IsClosed() && Door->GetLeaf()->GetRelativeRotation().IsNearlyZero(0.01));

	// It swings away from whoever opens it, from either side, so it never opens into them.
	AMazeTestPlayer* Inside = T.Make<AMazeTestPlayer>(FVector(-200.0, 0.0, 100.0));
	AMazeTestPlayer* Outside = T.Make<AMazeTestPlayer>(FVector(200.0, 0.0, 100.0));
	Door->ForceUnlock(Inside);
	TestTrue(TEXT("opened from inside, it swings out"), Door->GetMover()->IsOpen() && BoxOf(Parts(TEXT("LeafParts"))).GetCenter().X > 20.0);
	Door->Relock();
	Door->ForceUnlock(Outside);
	TestTrue(TEXT("opened from outside, it swings in"), BoxOf(Parts(TEXT("LeafParts"))).GetCenter().X < -20.0);
	Door->Relock();
	Door->bHingeOnLeft = true;
	Door->bOpensIntoRoom = true;
	Door->RebuildDoor();
	Door->ForceUnlock(Inside);
	TestTrue(TEXT("the same with the hinges on the other side"), BoxOf(Parts(TEXT("LeafParts"))).GetCenter().X > 20.0);
	Door->Relock();
	Door->ForceUnlock();
	TestTrue(TEXT("opened by nobody, it swings the way it is set to"), BoxOf(Parts(TEXT("LeafParts"))).GetCenter().X < -20.0);
	Door->Relock();
	Door->GetMover()->bOpenAwayFromOpener = false;
	Door->ForceUnlock(Outside);
	TestTrue(TEXT("told not to choose, it swings the way it is set to"), BoxOf(Parts(TEXT("LeafParts"))).GetCenter().X < -20.0);
	Door->Relock();
	Door->GetMover()->OpenAwayFrom(Outside);
	TestTrue(TEXT("Open Away From chooses whatever the setting"), BoxOf(Parts(TEXT("LeafParts"))).GetCenter().X < -20.0);
	Door->GetMover()->Close();
	Door->GetMover()->OpenAwayFrom(Inside);
	TestTrue(TEXT("and from the other side"), BoxOf(Parts(TEXT("LeafParts"))).GetCenter().X > 20.0);
	Door->GetMover()->Close();

	// A sliding door: no hinges, and it slides by its own size towards the hinge side, or straight up.
	const FBox Shut = BoxOf(Parts(TEXT("LeafParts")));
	Door->Opening = EMazeDoorOpening::SlideSideways;
	Door->RebuildDoor();
	TestEqual(TEXT("a sliding door has no hinges"), Parts(TEXT("HingeParts"))->GetInstanceCount(), 0);
	TestEqual(TEXT("and a pull bar on two posts on each face, not a lever"), Parts(TEXT("MetalParts"))->GetInstanceCount(), 7);
	FBox Pull = BoxOf(Parts(TEXT("MetalParts")));
	TestTrue(TEXT("the pull stands off the door but stays inside the wall"), Pull.Max.X > 5.0 && Pull.Max.X < Door->FrameDepth * 0.5 && Pull.Min.X > -Door->FrameDepth * 0.5);
	TestTrue(TEXT("the mover is set to slide left"), Door->GetMover()->Mode == EMazeDoorMode::Slide && Door->GetMover()->Direction == EMazeDoorDirection::Left);
	Door->ForceUnlock(Inside);
	FBox Slid = BoxOf(Parts(TEXT("LeafParts")));
	TestTrue(TEXT("slid clear of the doorway, into the wall"), Slid.Max.Y <= Shut.Min.Y + 0.1 && FMath::IsNearlyEqual(Slid.GetCenter().X, Shut.GetCenter().X, 0.1) && FMath::IsNearlyEqual(Slid.Min.Z, Shut.Min.Z, 0.1));
	TestTrue(TEXT("the frame stays"), FMath::IsNearlyEqual(BoxOf(Parts(TEXT("FrameParts"))).GetCenter().Y, 0.0, 0.1));
	Door->Relock();
	TestTrue(TEXT("and slides back"), BoxOf(Parts(TEXT("LeafParts"))).Min.Equals(Shut.Min, 0.1));
	Door->bHingeOnLeft = false;
	Door->RebuildDoor();
	TestTrue(TEXT("or to the right"), Door->GetMover()->Direction == EMazeDoorDirection::Right);
	Door->Opening = EMazeDoorOpening::SlideUp;
	Door->RebuildDoor();
	Door->ForceUnlock(Inside);
	Slid = BoxOf(Parts(TEXT("LeafParts")));
	TestTrue(TEXT("slides up clear of the doorway"), Slid.Min.Z >= Shut.Max.Z - 0.1 && FMath::IsNearlyEqual(Slid.GetCenter().Y, Shut.GetCenter().Y, 0.1));
	Door->Relock();

	// Custom leaves the mover as it was set; Swing puts the hinges and the turn back.
	Door->Opening = EMazeDoorOpening::Custom;
	Door->GetMover()->Mode = EMazeDoorMode::Scale;
	Door->RebuildDoor();
	TestTrue(TEXT("custom keeps the mover's own settings"), Door->GetMover()->Mode == EMazeDoorMode::Scale && Parts(TEXT("HingeParts"))->GetInstanceCount() == 4);
	Door->Opening = EMazeDoorOpening::Swing;
	Door->RebuildDoor();
	TestTrue(TEXT("swing puts it back"), Door->GetMover()->Mode == EMazeDoorMode::Rotate && Door->GetMover()->Axis == EMazeDoorAxis::Z && Parts(TEXT("HingeParts"))->GetInstanceCount() == 4);
	TestEqual(TEXT("and the lever handle"), Parts(TEXT("MetalParts"))->GetInstanceCount(), 4);

	// A pair of doors: two doors meeting in the middle, each hinged on its own side.
	TestTrue(TEXT("one door has no second door"), !Door->IsDouble() && Parts(TEXT("SecondLeafParts"))->GetInstanceCount() == 0 && Parts(TEXT("SecondMetalParts"))->GetInstanceCount() == 0);
	UStaticMeshComponent* SecondGlass = FindObject<UStaticMeshComponent>(Door, TEXT("SecondGlass"));
	TestTrue(TEXT("nor a second pane to bump into"), SecondGlass && !SecondGlass->IsVisible() && SecondGlass->GetCollisionEnabled() == ECollisionEnabled::NoCollision);
	Door->bGlassBlocks = true;
	Door->WindowWidth = 30.f;
	Door->WindowHeight = 45.f;
	Door->FrameWidth = 5.f;
	Door->Leaves = EMazeDoorLeaves::Double;
	Door->SetOpeningSize(FVector(25.0, 200.0, 220.0));
	TestTrue(TEXT("is a pair"), Door->IsDouble());
	TestEqual(TEXT("hinges on both posts"), Parts(TEXT("HingeParts"))->GetInstanceCount(), 8);
	TestEqual(TEXT("the second door has its panels and trim"), Parts(TEXT("SecondLeafParts"))->GetInstanceCount(), 8);
	TestEqual(TEXT("and its own handle"), Parts(TEXT("SecondMetalParts"))->GetInstanceCount(), 4);
	FBox First = BoxOf(Parts(TEXT("LeafParts")));
	FBox Second = BoxOf(Parts(TEXT("SecondLeafParts")));
	TestTrue(TEXT("they share the doorway and meet in the middle"), FMath::IsNearlyEqual(First.Min.Y, -95.0, 0.1) && First.Max.Y < 0.0 && First.Max.Y > -1.0
		&& Second.Min.Y > 0.0 && Second.Min.Y < 1.0 && FMath::IsNearlyEqual(Second.Max.Y, 95.0, 0.1));
	FBox SecondPane = BoxOf(SecondGlass);
	TestTrue(TEXT("each has its window in its own middle"), FMath::IsNearlyEqual(BoxOf(Glass).GetCenter().Y, First.GetCenter().Y, 0.5) && FMath::IsNearlyEqual(SecondPane.GetCenter().Y, Second.GetCenter().Y, 0.5)
		&& SecondGlass->GetCollisionEnabled() != ECollisionEnabled::NoCollision);
	TestTrue(TEXT("handles face each other across the middle"), BoxOf(Parts(TEXT("MetalParts"))).GetCenter().Y < 0.0 && FMath::Abs(BoxOf(Parts(TEXT("MetalParts"))).Max.Y) < 1.0);
	TestTrue(TEXT("hinged on the outside edges"), Door->GetMover()->Hinge == EMazeDoorSide::Left && Door->GetSecondMover()->Hinge == EMazeDoorSide::Right
		&& Door->GetSecondMover()->GetDoor() == Door->GetSecondLeaf());

	// Both open together, away from whoever opened them, and shut together.
	Door->GetMover()->bOpenAwayFromOpener = true;
	Door->ForceUnlock(Inside);
	TestTrue(TEXT("both doors open"), Door->GetMover()->IsOpen() && Door->GetSecondMover()->IsOpen());
	First = BoxOf(Parts(TEXT("LeafParts")));
	Second = BoxOf(Parts(TEXT("SecondLeafParts")));
	TestTrue(TEXT("both swing away from the opener, each round its own post"), First.GetCenter().X > 20.0 && Second.GetCenter().X > 20.0 && First.GetCenter().Y < -80.0 && Second.GetCenter().Y > 80.0);
	Door->Relock();
	TestTrue(TEXT("both shut"), Door->GetMover()->IsClosed() && Door->GetSecondMover()->IsClosed());
	Door->ForceUnlock(Outside);
	TestTrue(TEXT("and the other way from the other side"), BoxOf(Parts(TEXT("LeafParts"))).GetCenter().X < -20.0 && BoxOf(Parts(TEXT("SecondLeafParts"))).GetCenter().X < -20.0);
	Door->Relock();

	// A sliding pair slides apart, or up together.
	Door->Opening = EMazeDoorOpening::SlideSideways;
	Door->RebuildDoor();
	TestTrue(TEXT("a sliding pair has no hinges, and a pull each"), Parts(TEXT("HingeParts"))->GetInstanceCount() == 0 && Parts(TEXT("SecondMetalParts"))->GetInstanceCount() == 7);
	Door->ForceUnlock(Inside);
	First = BoxOf(Parts(TEXT("LeafParts")));
	Second = BoxOf(Parts(TEXT("SecondLeafParts")));
	TestTrue(TEXT("they slide apart, clear of the doorway"), First.Max.Y <= -95.0 + 0.1 && Second.Min.Y >= 95.0 - 0.1);
	Door->Relock();
	Door->Opening = EMazeDoorOpening::SlideUp;
	Door->RebuildDoor();
	Door->ForceUnlock(Inside);
	TestTrue(TEXT("or up together"), BoxOf(Parts(TEXT("LeafParts"))).Min.Z > 200.0 && BoxOf(Parts(TEXT("SecondLeafParts"))).Min.Z > 200.0);
	Door->Relock();

	// Double If Wide: a pair in a wide doorway, one door in a narrow one.
	Door->Opening = EMazeDoorOpening::Swing;
	Door->Leaves = EMazeDoorLeaves::DoubleIfWide;
	Door->SetOpeningSize(FVector(25.0, 100.0, 220.0));
	TestTrue(TEXT("narrow: one door"), !Door->IsDouble() && Parts(TEXT("SecondLeafParts"))->GetInstanceCount() == 0 && Parts(TEXT("HingeParts"))->GetInstanceCount() == 4
		&& FMath::IsNearlyEqual(BoxOf(Parts(TEXT("LeafParts"))).GetSize().Y, 90.0, 0.1));
	Door->SetOpeningSize(FVector(25.0, 200.0, 220.0));
	TestTrue(TEXT("wide: a pair"), Door->IsDouble() && Parts(TEXT("SecondLeafParts"))->GetInstanceCount() == 8);
	Door->Leaves = EMazeDoorLeaves::Single;
	Door->RebuildDoor();
	TestTrue(TEXT("back to one door across the whole doorway"), !Door->IsDouble() && FMath::IsNearlyEqual(BoxOf(Parts(TEXT("LeafParts"))).GetSize().Y, 190.0, 0.1));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
